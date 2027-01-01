//
// FILE            corTreeBin.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The cor format - see corTreeBin.h, and coraine's doc/cor-protocol.md.
//
// Encoder and decoder in one file, deliberately: the wire constants below are the format, and they
// are shared by exactly these two and nothing else.
//
#include <stdbool.h>                              // bool
#include <stdint.h>                               // uint8_t, uint16_t, uint32_t, uint64_t
#include <stdlib.h>                               // malloc, realloc, calloc, free
#include <string.h>                               // memcpy, memmove, memchr, memset, strlen, strcmp, strstr, strncmp
#include <math.h>                                 // fabs
#include <float.h>                                // FLT_MAX

#include "corBase/corMemory.h"                    // corMalloc, corCalloc, corRealloc
#include "corAlloc/CorAlloc.h"                    // CorAlloc
#include "corAlloc/corAlloc.h"                    // corAlloc
#include "corTree/CorNode.h"                      // CorNode
#include "corTree/corTreeBin.h"                   // Own interface



// -----------------------------------------------------------------------------
//
// The tag byte
//
enum
{
  TAG_TYPE_MASK     = 0x07,     // bits 0-2: CorValueType
  TAG_NAME_SHIFT    = 3,        // bits 3-4: name mode
  TAG_NAME_MASK     = 0x18,
  TAG_FLAGS_SHIFT   = 5,        // bits 5-7: per value type
};

enum
{
  NAME_NONE         = 0,        // an array element
  NAME_TERM         = 1,        // a core-term id
  NAME_NEW          = 2,        // a string - and, room permitting, the names table's next entry
  NAME_INDEX        = 3         // an index into the names table
};

enum
{
  INT_VARINT        = 7,        // flags 0-6 are the integer itself; 7: a zigzag varint follows
  FLOAT_32          = 1,        // flags bit 0: 4 bytes (lossless as a float32), else 8
  STRING_TERM       = 1,        // flags bit 0: the value is a core-term id, not a string
  KIND_BYTE         = 7         // an object's flags are its kind, 0-6; 7: the kind is in the next byte
};

enum
{
  NS_NONE           = 0,        // the string has no namespace part - it is all local
  NS_NEW            = 1,        // a namespace follows inline - and is the namespace table's next entry
  NS_INDEX_BASE     = 2         // 2 + an index into the namespace table
};

enum
{
  NAMESPACE_MAX     = 1024,     // the writer's: a string whose namespace part is longer goes whole
  DEPTH_MAX         = 256       // containers inside the top node's: neither written nor read deeper
};

//
// A core-term id - the first byte says how long it is:
//   0x00-0xEF            the id itself: 0-239, one byte
//   0xF0-0xFE  b         240 + ((first - 0xF0) << 8 | b): 240-4079, two bytes
//   0xFF       lo hi     the id, little-endian: three bytes - any id, the rest
//
enum
{
  TERM_TWO_LEAD     = 0xF0,
  TERM_TWO_BASE     = 240,
  TERM_TWO_END      = 240 + 15 * 256,   // 4080: the first id that does not fit in two bytes
  TERM_ESCAPE       = 0xFF
};



// -----------------------------------------------------------------------------
//
// tableHash - FNV-1a
//
static uint32_t tableHash(const char* s)
{
  uint32_t h = 2166136261u;

  while (*s != 0)
  {
    h ^= (uint8_t) *s++;
    h *= 16777619u;
  }

  return h;
}



// -----------------------------------------------------------------------------
//
// tableInit -
//
static bool tableInit(CorBinTable* tP, int max)
{
  memset(tP, 0, sizeof(CorBinTable));

  tP->max      = max;
  tP->hashSize = 16;

  while (tP->hashSize < max * 2)
    tP->hashSize *= 2;

  tP->stringV = corCalloc(max > 0 ? max : 1, sizeof(char*));
  tP->hashV   = corCalloc(tP->hashSize, sizeof(int));

  return (tP->stringV != NULL) && (tP->hashV != NULL);
}



// -----------------------------------------------------------------------------
//
// tableLookup - the index of s, or -1
//
static int tableLookup(CorBinTable* tP, const char* s)
{
  uint32_t mask = tP->hashSize - 1;

  for (uint32_t ix = tableHash(s) & mask; tP->hashV[ix] != 0; ix = (ix + 1) & mask)
  {
    int index = tP->hashV[ix] - 1;

    if (strcmp(tP->stringV[index], s) == 0)
      return index;
  }

  return -1;
}



// -----------------------------------------------------------------------------
//
// tableAdd - the next entry, a copy of s[0..len); false when the table is full (or out of memory)
//
// Writer and reader call this at the same point of the stream, so their tables stay identical - a
// full table is full on both sides.
//
static bool tableAdd(CorBinTable* tP, const char* s, int len)
{
  if (tP->count >= tP->max)
    return false;

  char* copy = corMalloc(len + 1);
  if (copy == NULL)
    return false;

  memcpy(copy, s, len);
  copy[len] = 0;

  uint32_t mask = tP->hashSize - 1;
  uint32_t ix   = tableHash(copy) & mask;

  while (tP->hashV[ix] != 0)
    ix = (ix + 1) & mask;

  tP->stringV[tP->count] = copy;
  tP->hashV[ix]          = ++tP->count;

  return true;
}



// -----------------------------------------------------------------------------
//
// tableRelease -
//
static void tableRelease(CorBinTable* tP)
{
  for (int i = 0; i < tP->count; i++)
    free(tP->stringV[i]);

  free(tP->stringV);
  free(tP->hashV);
  memset(tP, 0, sizeof(CorBinTable));
}



// -----------------------------------------------------------------------------
//
// corTreeBinTablesInit -
//
bool corTreeBinTablesInit(CorBinTables* tablesP, int namespacesMax, int namesMax)
{
  memset(tablesP, 0, sizeof(CorBinTables));          // all of it: corTreeBinTablesRelease is right after a failed init too

  return tableInit(&tablesP->namespaces, namespacesMax) && tableInit(&tablesP->names, namesMax);
}



// -----------------------------------------------------------------------------
//
// corTreeBinTablesPreload -
//
bool corTreeBinTablesPreload(CorBinTables* tablesP, const char** namespaceV, int count)
{
  for (int i = 0; i < count; i++)
  {
    if (tableAdd(&tablesP->namespaces, namespaceV[i], strlen(namespaceV[i])) == false)
      return false;
  }

  return true;
}



// -----------------------------------------------------------------------------
//
// corTreeBinTablesRelease -
//
void corTreeBinTablesRelease(CorBinTables* tablesP)
{
  tableRelease(&tablesP->namespaces);
  tableRelease(&tablesP->names);

  if (tablesP->cacheP != NULL) free(tablesP->cacheP);
  tablesP->cacheP = NULL;
}



// =============================================================================
//
// ENCODER
//
// =============================================================================



// -----------------------------------------------------------------------------
//
// roomGrow - the buffer grown so that n more bytes fit (room's slow path, out of line)
//
static __attribute__((noinline, cold)) bool roomGrow(CorBinBuffer* bP, int n)
{
  //
  // In 64 bits, and refused past an int - CorBinBuffer's length is one. Doubled in an int, a buffer
  // past 1 GiB overflowed and this loop never ended
  //
  long long need = (long long) bP->len + n;
  long long size = (bP->size == 0) ? 256 : bP->size;

  if (need > 0x7FFFFFFF)
    return false;

  while (size < need)
    size *= 2;
  if (size > 0x7FFFFFFF)
    size = 0x7FFFFFFF;

  char* buf = corRealloc(bP->buf, (size_t) size);
  if (buf == NULL)
    return false;

  bP->buf  = buf;
  bP->size = (int) size;

  return true;
}



// -----------------------------------------------------------------------------
//
// room - make sure n more bytes fit; inline: nearly always they do
//
static inline bool room(CorBinBuffer* bP, int n)
{
  return (n <= bP->size - bP->len) ? true : roomGrow(bP, n);     // never len + n: past an int it is negative, and "fits"
}



// -----------------------------------------------------------------------------
//
// putByte -
//
static inline bool putByte(CorBinBuffer* bP, uint8_t b)
{
  if (room(bP, 1) == false)
    return false;

  bP->buf[bP->len++] = (char) b;
  return true;
}



// -----------------------------------------------------------------------------
//
// varintLen - the bytes a value takes as an unsigned LEB128 varint
//
static int varintLen(uint64_t v)
{
  int n = 1;

  while (v >= 0x80)
  {
    v >>= 7;
    ++n;
  }

  return n;
}



// -----------------------------------------------------------------------------
//
// varintWrite - into p, which has room; the bytes written
//
static int varintWrite(uint8_t* p, uint64_t v)
{
  int n = 0;

  while (v >= 0x80)
  {
    p[n++] = (uint8_t) (v | 0x80);
    v >>= 7;
  }
  p[n++] = (uint8_t) v;

  return n;
}



// -----------------------------------------------------------------------------
//
// copySmall - memcpy, inline for the short strings a tree is made of: two overlapping loads, never past either end
//
static inline void copySmall(uint8_t* d, const char* s, int n)
{
  if (n > 16)
    memcpy(d, s, n);
  else if (n >= 8)
  {
    uint64_t a, b;

    memcpy(&a, s, 8);
    memcpy(&b, &s[n - 8], 8);
    memcpy(d, &a, 8);
    memcpy(&d[n - 8], &b, 8);
  }
  else if (n >= 4)
  {
    uint32_t a, b;

    memcpy(&a, s, 4);
    memcpy(&b, &s[n - 4], 4);
    memcpy(d, &a, 4);
    memcpy(&d[n - 4], &b, 4);
  }
  else
  {
    for (int i = 0; i < n; i++)
      d[i] = (uint8_t) s[i];
  }
}



// -----------------------------------------------------------------------------
//
// putVarint -
//
static inline bool putVarint(CorBinBuffer* bP, uint64_t v)
{
  if (room(bP, 10) == false)
    return false;

  bP->len += varintWrite((uint8_t*) &bP->buf[bP->len], v);
  return true;
}



// -----------------------------------------------------------------------------
//
// putTerm - a core-term id: one byte, two, or the escape and two (the enum above)
//
static inline bool putTerm(CorBinBuffer* bP, uint16_t termId)
{
  if (termId < TERM_TWO_BASE)
    return putByte(bP, (uint8_t) termId);

  if (room(bP, 3) == false)                       // the bytes straight into the buffer: a local array would cost the caller a stack canary
    return false;

  uint8_t* p = (uint8_t*) &bP->buf[bP->len];

  if (termId < TERM_TWO_END)
  {
    unsigned int v = termId - TERM_TWO_BASE;

    p[0]     = (uint8_t) (TERM_TWO_LEAD + (v >> 8));
    p[1]     = (uint8_t) (v & 0xFF);
    bP->len += 2;
    return true;
  }

  p[0]     = TERM_ESCAPE;
  p[1]     = (uint8_t) (termId & 0xFF);
  p[2]     = (uint8_t) (termId >> 8);
  bP->len += 3;
  return true;
}



// -----------------------------------------------------------------------------
//
// putLocal - varint length, the bytes, the NUL
//
static inline bool putLocal(CorBinBuffer* bP, const char* s, int len)
{
  if (room(bP, 10 + len + 1) == false)
    return false;

  uint8_t* p = (uint8_t*) &bP->buf[bP->len];
  int      n = varintWrite(p, (uint64_t) len);

  copySmall(&p[n], s, len);
  p[n + len] = 0;
  bP->len += n + len + 1;

  return true;
}



// -----------------------------------------------------------------------------
//
// namespaceSplit - where an IRI's namespace ends (after its last '/', '#' or ':'), or 0 for no split; *lenP the length
//
// Only an IRI is split: something with "://", or a URN. A timestamp has ':' too, and splitting it
// would only fill the table with dates. Nor is a namespace longer than NAMESPACE_MAX - putStringNs has it
// on the stack, which can be a coroutine's, and the length is the sender's to choose. One walk of the string: its length, the last separator and
// the "://" all found on the way.
//
static int namespaceSplit(const char* s, int* lenP)
{
  bool iri   = (strncmp(s, "urn:", 4) == 0);
  int  split = 0;
  int  i;

  for (i = 0; s[i] != 0; i++)
  {
    char c = s[i];

    if ((c == '/') || (c == '#') || (c == ':'))
    {
      split = i + 1;

      if ((c == ':') && (s[i + 1] == '/') && (s[i + 2] == '/'))
        iri = true;
    }
  }

  *lenP = i;
  return ((iri == true) && (split <= NAMESPACE_MAX)) ? split : 0;
}



// -----------------------------------------------------------------------------
//
// putStringNs - a string with a namespace part: a reference to it (a new one inline, and the table's next entry) + the local part.
// Out of line: its buffer stays out of the callers' frames.
//
static __attribute__((noinline)) bool putStringNs(CorBinBuffer* bP, CorBinTables* tablesP, const char* s, int len, int split)
{
  char ns[NAMESPACE_MAX + 1];

  memcpy(ns, s, split);
  ns[split] = 0;

  int index = tableLookup(&tablesP->namespaces, ns);

  if (index >= 0)
    return putVarint(bP, NS_INDEX_BASE + index) && putLocal(bP, &s[split], len - split);

  //
  // A new namespace: inline, and the table's next entry - unless the table is full, when the
  // whole string simply goes as it is (the reader's table is full at the same point)
  //
  if (tableAdd(&tablesP->namespaces, ns, split) == false)
    return putVarint(bP, NS_NONE) && putLocal(bP, s, len);

  return putVarint(bP, NS_NEW) && putLocal(bP, ns, split) && putLocal(bP, &s[split], len - split);
}



// -----------------------------------------------------------------------------
//
// putString - a string not in the cache: its namespace part (table permitting) and its local part.
// Out of line: only long strings and first sightings come here, and its &len would give nodeEncode a stack canary.
//
static __attribute__((noinline)) bool putString(CorBinBuffer* bP, CorBinTables* tablesP, const char* s)
{
  int len;
  int split;

  if (tablesP != NULL)
    split = namespaceSplit(s, &len);
  else
  {
    len   = strlen(s);
    split = 0;
  }

  if (split == 0)
    return putVarint(bP, NS_NONE) && putLocal(bP, s, len);

  return putStringNs(bP, tablesP, s, len, split);
}



// -----------------------------------------------------------------------------
//
// CorBinStringCache - the writer's memory of the strings it has written on these tables
//
// Without it, every name costs two hashes and two strcmps (the core-term callback, then the names table)
// and every string value a hash (the core-term callback) and a walk (its namespace split). One fast hash
// over the string now finds all of it: its core-term id as a name and as a value, its names-table index,
// its namespace split and that namespace's index - each asked once and kept. Direct-mapped, a line an
// entry, two ways a set: a miss replaces the way not hit last, and the string it held is asked again when it
// comes back. Entries never move - a caller may hold one while it looks up another.
//
// What is kept is what the tables say, and the tables only grow: an index found stays right. The name's
// core-term id is kept only for a node that carries no termId of its own - a classified node is the
// codec's to answer (nameTermId reads it), an unclassified one's answer depends on the name alone.
//
enum
{
  CACHE_SET_BITS    = 7,       // 128 sets of 2 ways
  CACHE_ENTRIES     = 2 << CACHE_SET_BITS,
  CACHE_STRING_MAX  = 39,      // longer strings are not cached
  KNOWN_NAME_TERM   = 0x01,
  KNOWN_VALUE_TERM  = 0x02,
  KNOWN_NAME_INDEX  = 0x04,
  KNOWN_NS_INDEX    = 0x08
};

typedef struct CacheEntry
{
  uint64_t  hash;              // 0: empty
  int32_t   nameIndex;         // the names-table index, -1: not in it
  int32_t   nsIndex;           // the namespace-table index of s[0..split), -1: not in it
  uint16_t  nameTerm;
  uint16_t  valueTerm;
  uint8_t   len;
  uint8_t   split;             // namespaceSplit's answer
  uint8_t   known;             // KNOWN_*: which of the above have been asked
  uint8_t   victim;            // in a set's first way only: the way a miss replaces (the one not hit last)
  char      s[CACHE_STRING_MAX + 1];
} CacheEntry;                  // 64 bytes

typedef struct CorBinStringCache
{
  CacheEntry  entry[CACHE_ENTRIES];
  char        slack[16];       // a string is copied out in 8-byte words: the last entry's last word reads into this
} CorBinStringCache;



// -----------------------------------------------------------------------------
//
// stringHash - eight bytes a step, the tail as one more (overlapping) load - no byte loop; never 0 (0 marks an
// empty entry). The length goes in first: strings of different lengths that share their bytes hash apart.
//
static inline uint64_t load64(const char* p) { uint64_t w; memcpy(&w, p, 8); return w; }
static inline uint64_t load32(const char* p) { uint32_t w; memcpy(&w, p, 4); return w; }

static inline uint64_t mix(uint64_t h, uint64_t w)
{
  h = (h ^ w) * 0xFF51AFD7ED558CCDull;
  return h ^ (h >> 32);
}

static inline uint64_t stringHash(const char* s, int len)
{
  uint64_t h = 0x9E3779B97F4A7C15ull ^ (uint64_t) len;

  if (len >= 8)
  {
    int i = 0;

    for (; i + 8 <= len; i += 8)
      h = mix(h, load64(&s[i]));

    if (i < len)
      h = mix(h, load64(&s[len - 8]));
  }
  else if (len >= 4)
    h = mix(h, (load32(s) << 32) | load32(&s[len - 4]));
  else if (len > 0)
    h = mix(h, (uint64_t) (uint8_t) s[0] | ((uint64_t) (uint8_t) s[len / 2] << 8) | ((uint64_t) (uint8_t) s[len - 1] << 16));

  return h | 1;
}



// -----------------------------------------------------------------------------
//
// stringEqual - n bytes, the same overlapping loads (n is a cached string's length, at most CACHE_STRING_MAX)
//
static inline bool stringEqual(const char* a, const char* b, int n)
{
  if (n >= 8)
  {
    int i = 0;

    for (; i + 8 <= n; i += 8)
    {
      if (load64(&a[i]) != load64(&b[i]))
        return false;
    }

    return (i == n) || (load64(&a[n - 8]) == load64(&b[n - 8]));
  }

  if (n >= 4)
    return (load32(a) == load32(b)) && (load32(&a[n - 4]) == load32(&b[n - 4]));

  return (n == 0) || ((a[0] == b[0]) && (a[n / 2] == b[n / 2]) && (a[n - 1] == b[n - 1]));      // 1-3 bytes: these are all of them
}



// -----------------------------------------------------------------------------
//
// cacheFill - a new string into an entry (out of line: the miss path's locals stay out of the hit path's frame)
//
static __attribute__((noinline)) CacheEntry* cacheFill(CacheEntry* eP, const char* s, int len, uint64_t h)
{
  int splitLen;

  eP->hash  = h;
  eP->len   = (uint8_t) len;
  eP->split = (uint8_t) namespaceSplit(s, &splitLen);
  eP->known = 0;
  memcpy(eP->s, s, len + 1);

  return eP;
}



// -----------------------------------------------------------------------------
//
// cacheGet - the string's entry, filled with its length, split and copy if new; NULL: not cached.
//
// The entry returned last is never the one replaced: its set's victim is the other way. So a node's name and value, looked up
// one after the other, can both be held.
//
static inline CacheEntry* cacheGet(CorBinTables* tablesP, const char* s)
{
  int len = strlen(s);

  if (len > CACHE_STRING_MAX)
    return NULL;

  if (tablesP->cacheP == NULL)
  {
    tablesP->cacheP = corCalloc(1, sizeof(CorBinStringCache));
    if (tablesP->cacheP == NULL)
      return NULL;
  }

  uint64_t    h    = stringHash(s, len);
  CacheEntry* setP = &tablesP->cacheP->entry[((h * 0x9E3779B97F4A7C15ull) >> (64 - CACHE_SET_BITS)) * 2];   // a product's top bits depend on all of h's

  for (int way = 0; way < 2; way++)
  {
    CacheEntry* wP = &setP[way];

    if ((wP->hash == h) && (wP->len == len) && (stringEqual(wP->s, s, len) == true))
    {
      setP->victim = (uint8_t) (1 - way);
      return wP;
    }
  }

  int         way = setP->victim;
  CacheEntry* eP  = &setP[way];

  setP->victim = (uint8_t) (1 - way);

  return cacheFill(eP, s, len, h);
}



// -----------------------------------------------------------------------------
//
// putLocalCopy - a local part from a cache entry: its length, its bytes and the terminating NUL, copied
// in 8-byte words (the entry holds the NUL; the buffer gets room for the last word's overshoot)
//
static inline bool putLocalCopy(CorBinBuffer* bP, const char* s, int len, uint64_t nsCode)
{
  if (room(bP, 20 + len + 8) == false)
    return false;

  uint8_t* p = (uint8_t*) &bP->buf[bP->len];
  int      n = varintWrite(p, nsCode);

  n += varintWrite(&p[n], (uint64_t) len);

  for (int i = 0; i <= len; i += 8)
    memcpy(&p[n + i], &s[i], 8);

  bP->len += n + len + 1;
  return true;
}



// -----------------------------------------------------------------------------
//
// nsIndexLearn - the namespace part's table index, into the entry (out of line: its buffer stays out of nodeEncode's frame)
//
static __attribute__((noinline)) void nsIndexLearn(CorBinTables* tablesP, CacheEntry* eP)
{
  char ns[CACHE_STRING_MAX + 1];

  memcpy(ns, eP->s, eP->split);
  ns[eP->split] = 0;

  eP->nsIndex  = tableLookup(&tablesP->namespaces, ns);
  eP->known   |= KNOWN_NS_INDEX;
}



// -----------------------------------------------------------------------------
//
// putStringCached - putString, for a string with a cache entry
//
static bool putStringCached(CorBinBuffer* bP, CorBinTables* tablesP, CacheEntry* eP)
{
  int split = eP->split;

  if (split == 0)
    return putLocalCopy(bP, eP->s, eP->len, NS_NONE);

  if ((eP->known & KNOWN_NS_INDEX) == 0)
    nsIndexLearn(tablesP, eP);

  if (eP->nsIndex >= 0)
    return putLocalCopy(bP, &eP->s[split], eP->len - split, NS_INDEX_BASE + eP->nsIndex);

  //
  // A namespace not in the table: the plain path adds it (or, the table full, sends the string whole) - the
  // next time it is looked up again
  //
  eP->known &= ~KNOWN_NS_INDEX;
  return putString(bP, tablesP, eP->s);
}



// -----------------------------------------------------------------------------
//
// EncodeContext - what every level of one encode shares: one argument down the recursion, not four
//
typedef struct EncodeContext
{
  const CorBinCodec*  codecP;
  CorBinTables*       tablesP;
  CorBinBuffer*       bP;
  CorNode*            foldedP;       // objectKind's answer - copied out at once, the next level reuses it
  int                 depth;         // of the node being written
} EncodeContext;



// -----------------------------------------------------------------------------
//
// nodeEncode -
//
static bool nodeEncode(CorNode* nodeP, EncodeContext* ctxP, bool inArray)
{
  const CorBinCodec* codecP  = ctxP->codecP;
  CorBinTables*      tablesP = ctxP->tablesP;
  CorBinBuffer*      bP      = ctxP->bP;
  CorValueType type  = nodeP->type;
  uint8_t  flags     = 0;
  uint16_t valueTerm = 0;
  uint8_t  kind      = 0;
  CorNode* foldedP   = NULL;

  //
  // The name: none in an array, else a core-term id, a names-table index, or a new string
  //
  uint8_t  nameMode  = NAME_NONE;
  uint16_t nameTerm  = 0;
  int      nameIndex = -1;
  CacheEntry* nameP  = NULL;
  CacheEntry* valueP = NULL;

  if ((type == CorString) && (nodeP->value.s == NULL))       // corTreeString(kaP, name, NULL): no value, null on the wire
    type = CorNull;

  if ((inArray == false) && (nodeP->name != NULL))
  {
    //
    // Only through the callback: node->termId is the user's, and opaque here - corNgsild keeps a
    // "not a core term" marker in it (0x8000), which as an id on the wire would be nonsense
    //
    nameP = (tablesP != NULL) ? cacheGet(tablesP, nodeP->name) : NULL;

    if ((codecP != NULL) && (codecP->nameTermId != NULL))
    {
      if ((nameP == NULL) || (nodeP->termId != 0))
        nameTerm = codecP->nameTermId(nodeP);
      else
      {
        if ((nameP->known & KNOWN_NAME_TERM) == 0)
        {
          nameP->nameTerm  = codecP->nameTermId(nodeP);
          nameP->known    |= KNOWN_NAME_TERM;
        }
        nameTerm = nameP->nameTerm;
      }
    }

    if ((nameTerm != 0) && (codecP != NULL) && (codecP->termName != NULL))
      nameMode = NAME_TERM;
    else
    {
      if (nameP != NULL)
      {
        if ((nameP->known & KNOWN_NAME_INDEX) == 0)
        {
          nameP->nameIndex  = tableLookup(&tablesP->names, nodeP->name);
          nameP->known     |= KNOWN_NAME_INDEX;
        }
        nameIndex = nameP->nameIndex;
      }
      else
        nameIndex = (tablesP != NULL) ? tableLookup(&tablesP->names, nodeP->name) : -1;

      nameMode  = (nameIndex >= 0) ? NAME_INDEX : NAME_NEW;
    }
  }

  //
  // The value's flags
  //
  switch (type)
  {
  case CorInt:
    flags = ((nodeP->value.i >= 0) && (nodeP->value.i < INT_VARINT)) ? (uint8_t) nodeP->value.i : INT_VARINT;
    break;

  case CorFloat:
    //
    // Outside float's range the cast itself is undefined behaviour - so the range comes first
    //
    flags = ((fabs(nodeP->value.f) <= FLT_MAX) && (((double) (float) nodeP->value.f) == nodeP->value.f)) ? FLOAT_32 : 0;
    break;

  case CorBoolean:
    flags = (nodeP->value.b == true) ? 1 : 0;
    break;

  case CorString:
    valueP = (tablesP != NULL) ? cacheGet(tablesP, nodeP->value.s) : NULL;

    if ((codecP != NULL) && (codecP->valueTermId != NULL) && (codecP->termName != NULL))
    {
      if (valueP == NULL)
        valueTerm = codecP->valueTermId(nodeP->value.s);
      else
      {
        if ((valueP->known & KNOWN_VALUE_TERM) == 0)
        {
          valueP->valueTerm  = codecP->valueTermId(nodeP->value.s);
          valueP->known     |= KNOWN_VALUE_TERM;
        }
        valueTerm = valueP->valueTerm;
      }
    }
    flags = (valueTerm != 0) ? STRING_TERM : 0;
    break;

  case CorObject:
    if ((codecP != NULL) && (codecP->objectKind != NULL))
    {
      kind    = codecP->objectKind(nodeP, &ctxP->foldedP) & 0x0F;   // through the context: a local's address would cost every node a stack canary
      foldedP = ctxP->foldedP;
    }
    flags = (kind < KIND_BYTE) ? kind : KIND_BYTE;
    break;

  default:
    break;
  }

  if (putByte(bP, (uint8_t) type | (nameMode << TAG_NAME_SHIFT) | (flags << TAG_FLAGS_SHIFT)) == false)
    return false;

  if ((nodeP->type == CorObject) && (flags == KIND_BYTE) && (putByte(bP, kind) == false))
    return false;

  //
  // The name
  //
  if (nameMode == NAME_TERM)
  {
    if (putTerm(bP, nameTerm) == false)
      return false;
  }
  else if (nameMode == NAME_INDEX)
  {
    if (putVarint(bP, nameIndex) == false)
      return false;
  }
  else if (nameMode == NAME_NEW)
  {
    if (((nameP != NULL) ? putStringCached(bP, tablesP, nameP) : putString(bP, tablesP, nodeP->name)) == false)
      return false;

    if ((tablesP != NULL) && (tableAdd(&tablesP->names, nodeP->name, strlen(nodeP->name)) == true) && (nameP != NULL))
    {
      nameP->nameIndex  = tablesP->names.count - 1;
      nameP->known     |= KNOWN_NAME_INDEX;
    }
  }

  //
  // The value
  //
  switch (type)
  {
  case CorInt:
    if (flags == INT_VARINT)
    {
      uint64_t zz = ((uint64_t) nodeP->value.i << 1) ^ (uint64_t) (nodeP->value.i >> 63);
      return putVarint(bP, zz);
    }
    return true;

  case CorFloat:
    if (room(bP, 8) == false)
      return false;

    if (flags == FLOAT_32)
    {
      float f = (float) nodeP->value.f;

      memcpy(&bP->buf[bP->len], &f, 4);         // a fixed-size memcpy is a store - f stays a register
      bP->len += 4;
      return true;
    }

    memcpy(&bP->buf[bP->len], &nodeP->value.f, 8);
    bP->len += 8;
    return true;

  case CorString:
    if (valueTerm != 0)
      return putTerm(bP, valueTerm);
    return (valueP != NULL) ? putStringCached(bP, tablesP, valueP) : putString(bP, tablesP, nodeP->value.s);

  case CorObject:
  case CorArray:
    {
      //
      // The byte length precedes the children but is known only after them: one byte is reserved,
      // and only a container of 128 bytes or more moves its children to make room for a longer one
      //
      if (putByte(bP, 0) == false)
        return false;

      if ((++ctxP->depth > DEPTH_MAX) && (nodeP->value.head != NULL))   // the reader would refuse it
        return false;

      int lenAt = bP->len - 1;

      for (CorNode* childP = nodeP->value.head; childP != NULL; childP = childP->next)
      {
        if (childP == foldedP)
          continue;

        if (nodeEncode(childP, ctxP, nodeP->type == CorArray) == false)
          return false;
      }

      uint64_t childBytes = bP->len - (lenAt + 1);
      int      vlen       = varintLen(childBytes);

      if (vlen > 1)
      {
        if (room(bP, vlen - 1) == false)
          return false;

        memmove(&bP->buf[lenAt + vlen], &bP->buf[lenAt + 1], childBytes);
        bP->len += vlen - 1;
      }

      varintWrite((uint8_t*) &bP->buf[lenAt], childBytes);
      --ctxP->depth;
    }
    return true;

  default:                                         // boolean, null: all in the tag
    return true;
  }
}



// -----------------------------------------------------------------------------
//
// corTreeBinEncode -
//
bool corTreeBinEncode(CorNode* treeP, const CorBinCodec* codecP, CorBinTables* tablesP, CorBinBuffer* outP)
{
  EncodeContext ctx = { codecP, tablesP, outP, NULL, 0 };

  return nodeEncode(treeP, &ctx, false);
}



// =============================================================================
//
// DECODER
//
// Every read is bounds-checked against the end of the input: malformed bytes are an error, never a
// read past the buffer.
//
// =============================================================================



typedef struct Reader
{
  const uint8_t*      p;
  const uint8_t*      end;
  const CorBinCodec*  codecP;
  CorBinTables*       tablesP;
  CorAlloc*           kaP;
  const char*         error;
} Reader;



// -----------------------------------------------------------------------------
//
// fail -
//
static void* fail(Reader* rP, const char* error)
{
  if (rP->error == NULL)
    rP->error = error;

  return NULL;
}



// -----------------------------------------------------------------------------
//
// memAlloc - from the allocator, or malloc
//
static void* memAlloc(Reader* rP, int size)
{
  //
  // Rounded up to 8: the allocator hands out consecutive bytes, so an odd-length joined string would
  // leave the next CorNode misaligned - slow on x86, a fault on some ARM. (Found by UBSan.)
  //
  size = (size + 7) & ~7;

  return (rP->kaP != NULL) ? corAlloc(rP->kaP, size) : corMalloc(size);
}



// -----------------------------------------------------------------------------
//
// getByte -
//
static bool getByte(Reader* rP, uint8_t* bP)
{
  if (rP->p >= rP->end)
  {
    fail(rP, "truncated");
    return false;
  }

  *bP = *rP->p++;
  return true;
}



// -----------------------------------------------------------------------------
//
// getVarint -
//
static bool getVarint(Reader* rP, uint64_t* vP)
{
  uint64_t v     = 0;
  int      shift = 0;
  uint8_t  b;

  do
  {
    if ((shift > 63) || (getByte(rP, &b) == false))
    {
      fail(rP, "bad varint");
      return false;
    }

    v     |= (uint64_t) (b & 0x7F) << shift;
    shift += 7;
  } while ((b & 0x80) != 0);

  *vP = v;
  return true;
}



// -----------------------------------------------------------------------------
//
// getTerm - a core-term id, and its name
//
static const char* getTerm(Reader* rP, uint16_t* termIdP)
{
  uint8_t b;

  if (getByte(rP, &b) == false)
    return NULL;

  uint16_t termId = b;

  if (b == TERM_ESCAPE)
  {
    uint8_t lo, hi;

    if ((getByte(rP, &lo) == false) || (getByte(rP, &hi) == false))
      return NULL;

    termId = (uint16_t) (lo | (hi << 8));
  }
  else if (b >= TERM_TWO_LEAD)
  {
    uint8_t low;

    if (getByte(rP, &low) == false)
      return NULL;

    termId = (uint16_t) (TERM_TWO_BASE + (((b - TERM_TWO_LEAD) << 8) | low));
  }

  const char* name = ((rP->codecP != NULL) && (rP->codecP->termName != NULL)) ? rP->codecP->termName(termId) : NULL;

  if (name == NULL)
    return fail(rP, "unknown core-term id");

  *termIdP = termId;
  return name;
}



// -----------------------------------------------------------------------------
//
// getLocal - a varint-length string with its NUL, in place; *lenP its length
//
static const char* getLocal(Reader* rP, int* lenP)
{
  uint64_t len;

  if (getVarint(rP, &len) == false)
    return NULL;

  if (len >= (uint64_t) (rP->end - rP->p))                       // the bytes and the NUL
    return fail(rP, "string runs past the end");

  const char* s = (const char*) rP->p;

  if (s[len] != 0)
    return fail(rP, "string without its NUL");

  if (memchr(s, 0, len) != NULL)
    return fail(rP, "string with a NUL inside");

  rP->p += len + 1;
  *lenP  = (int) len;

  return s;
}



// -----------------------------------------------------------------------------
//
// getString - namespace reference + local part; in place unless it has a namespace
//
static const char* getString(Reader* rP)
{
  uint64_t    ns;
  int         len;
  const char* nsString;

  if (getVarint(rP, &ns) == false)
    return NULL;

  if (ns == NS_NONE)
    return getLocal(rP, &len);

  if (rP->tablesP == NULL)
    return fail(rP, "a namespace, and no tables");

  if (ns == NS_NEW)
  {
    int nsLen;

    if ((nsString = getLocal(rP, &nsLen)) == NULL)
      return NULL;

    if (tableAdd(&rP->tablesP->namespaces, nsString, nsLen) == false)
      return fail(rP, "a new namespace, and the table is full");
  }
  else
  {
    uint64_t index = ns - NS_INDEX_BASE;

    if (index >= (uint64_t) rP->tablesP->namespaces.count)
      return fail(rP, "namespace index out of range");

    nsString = rP->tablesP->namespaces.stringV[index];
  }

  const char* local = getLocal(rP, &len);
  if (local == NULL)
    return NULL;

  int   nsLen = strlen(nsString);
  char* joined = memAlloc(rP, nsLen + len + 1);

  if (joined == NULL)
    return fail(rP, "out of memory");

  memcpy(joined, nsString, nsLen);
  memcpy(&joined[nsLen], local, len + 1);

  return joined;
}



// -----------------------------------------------------------------------------
//
// nodeDecode -
//
static CorNode* nodeDecode(Reader* rP, int depth)
{
  uint8_t tag;

  if (depth > DEPTH_MAX)
    return fail(rP, "nested too deep");

  if (getByte(rP, &tag) == false)
    return NULL;

  uint8_t type     = tag & TAG_TYPE_MASK;
  uint8_t nameMode = (tag & TAG_NAME_MASK) >> TAG_NAME_SHIFT;
  uint8_t flags    = tag >> TAG_FLAGS_SHIFT;
  uint8_t kind     = 0;

  if ((type < CorString) || (type > CorArray))
    return fail(rP, "unknown value type");

  if (type == CorObject)
  {
    kind = flags;

    if ((flags == KIND_BYTE) && (getByte(rP, &kind) == false))
      return NULL;
  }

  CorNode* nodeP = memAlloc(rP, sizeof(CorNode));
  if (nodeP == NULL)
    return fail(rP, "out of memory");

  memset(nodeP, 0, sizeof(CorNode));
  nodeP->type = (CorValueType) type;

  //
  // The name
  //
  if (nameMode == NAME_TERM)
  {
    uint16_t termId;
    const char* name = getTerm(rP, &termId);

    if (name == NULL)
      return NULL;

    nodeP->name   = (char*) name;
    nodeP->termId = termId;
  }
  else if (nameMode == NAME_INDEX)
  {
    uint64_t index;

    if ((rP->tablesP == NULL) || (getVarint(rP, &index) == false) || (index >= (uint64_t) rP->tablesP->names.count))
      return fail(rP, "name index out of range");

    nodeP->name = rP->tablesP->names.stringV[index];
  }
  else if (nameMode == NAME_NEW)
  {
    const char* name = getString(rP);
    if (name == NULL)
      return NULL;

    nodeP->name = (char*) name;

    if (rP->tablesP != NULL)
      tableAdd(&rP->tablesP->names, name, strlen(name));
  }

  //
  // The value
  //
  switch (nodeP->type)
  {
  case CorInt:
    if (flags == INT_VARINT)
    {
      uint64_t zz;

      if (getVarint(rP, &zz) == false)
        return NULL;

      nodeP->value.i = (long long) ((zz >> 1) ^ (~(zz & 1) + 1));
    }
    else
      nodeP->value.i = flags;
    break;

  case CorFloat:
    if ((flags & FLOAT_32) != 0)
    {
      float f;

      if (rP->end - rP->p < 4)
        return fail(rP, "truncated");
      memcpy(&f, rP->p, 4);
      rP->p += 4;
      nodeP->value.f = f;
    }
    else
    {
      if (rP->end - rP->p < 8)
        return fail(rP, "truncated");
      memcpy(&nodeP->value.f, rP->p, 8);
      rP->p += 8;
    }
    break;

  case CorBoolean:
    nodeP->value.b = ((flags & 1) != 0);
    break;

  case CorString:
    if ((flags & STRING_TERM) != 0)
    {
      uint16_t termId;
      const char* s = getTerm(rP, &termId);

      if (s == NULL)
        return NULL;
      nodeP->value.s = (char*) s;
    }
    else
    {
      const char* s = getString(rP);

      if (s == NULL)
        return NULL;
      nodeP->value.s = (char*) s;
    }
    break;

  case CorObject:
  case CorArray:
    {
      uint64_t len;

      if (getVarint(rP, &len) == false)
        return NULL;

      if (len > (uint64_t) (rP->end - rP->p))
        return fail(rP, "container runs past the end");

      const uint8_t* end      = rP->p + len;
      const uint8_t* outerEnd = rP->end;

      rP->end = end;                                 // a child cannot run past its container
      while (rP->p < end)
      {
        CorNode* childP = nodeDecode(rP, depth + 1);

        if (childP == NULL)
          return NULL;

        if ((nodeP->type == CorArray) && (childP->name != NULL))
          return fail(rP, "a named array element");

        if ((nodeP->type == CorObject) && (childP->name == NULL))
          return fail(rP, "an unnamed object member");

        if (nodeP->value.tail == NULL)
          nodeP->value.head = childP;
        else
          nodeP->value.tail->next = childP;
        nodeP->value.tail = childP;
      }
      rP->end = outerEnd;

      if ((kind != 0) && (rP->codecP != NULL) && (rP->codecP->objectKindExpand != NULL))
        rP->codecP->objectKindExpand(nodeP, kind, rP->kaP);
    }
    break;

  case CorNull:
  case CorNone:                                    // not possible: refused above
    break;
  }

  return nodeP;
}



// -----------------------------------------------------------------------------
//
// corTreeBinDecode -
//
CorNode* corTreeBinDecode(const char* buf, int len, const CorBinCodec* codecP, CorBinTables* tablesP, CorAlloc* kaP, const char** errorP)
{
  Reader r = { (const uint8_t*) buf, (const uint8_t*) buf + len, codecP, tablesP, kaP, NULL };

  CorNode* treeP = nodeDecode(&r, 0);

  if ((treeP != NULL) && (r.p != r.end))
  {
    treeP   = NULL;
    r.error = "bytes after the tree";
  }

  if (errorP != NULL)
    *errorP = (treeP == NULL) ? r.error : NULL;

  return treeP;
}
