//
// FILE            corTreeBinTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#include <math.h>                       // INFINITY, NAN, isnan
#include <pthread.h>                    // pthread_attr_setstacksize
#include <stdlib.h>                     // malloc, free
#include <string.h>                     // memcmp, memset

#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corTree/corTreeBin.h"
#include "corTree/corTreeEqual.h"       // corTreeEqual
#include "corTree/corTreeChildPrepend.h" // corTreeChildPrepend

#include "mocks.h"                      // mallocMock, callocMock, reallocMock
#include "testTree.h"                   // testTree, testText

#define TREE "{s:text,e:-,i:-5,j:3,k:7,l:123456789012,f:0.25,g:0.1,t:true,u:false,n:null,a:[1,[2,{x:3}],y],o:{p:{}},s2:text}"



// -----------------------------------------------------------------------------
//
// The codec of the tests: core terms "t<id>", an object with a member "kind" is of that kind
//
static uint16_t termOf(const char* s)
{
  return ((s[0] == 't') && (s[1] >= '1') && (s[1] <= '9')) ? (uint16_t) atoi(&s[1]) : 0;
}

static uint16_t nameTermId(CorNode* nodeP)
{
  return termOf(nodeP->name);
}

static const char* termName(uint16_t termId)
{
  static char nameV[65536][8];

  if (termId == 9)                                                      // the one it does not know
    return NULL;
  snprintf(nameV[termId], sizeof(nameV[termId]), "t%d", termId);
  return nameV[termId];
}

static uint8_t objectKind(CorNode* objectP, CorNode** foldedP)
{
  *foldedP = NULL;
  for (CorNode* childP = objectP->value.head; childP != NULL; childP = childP->next)
  {
    if (strcmp(childP->name, "kind") == 0)
    {
      *foldedP = childP;
      return (uint8_t) childP->value.i;
    }
  }
  return 0;
}

static void objectKindExpand(CorNode* objectP, uint8_t kind, CorAlloc* kaP)
{
  corTreeChildAdd(objectP, corTreeInteger(kaP, "kind", kind));
}

static const CorBinCodec codec = { nameTermId, termOf, termName, objectKind, objectKindExpand };



static CorAlloc ka;
static char     kaBuf[4096];

static void allocStart(void)
{
  corAllocBufferInit(&ka, kaBuf, sizeof(kaBuf), 16 * 1024, NULL, "test");
  testAllocP = &ka;
}

static void allocEnd(void)
{
  corAllocBufferReset(&ka, false);
}


//
// roundTrip - encoded and decoded, the same tree comes out; the encoded length
//
static int roundTrip(CorNode* treeP, const CorBinCodec* codecP, CorBinTables* outP, CorBinTables* inP)
{
  CorBinBuffer buf    = { NULL, 0, 0 };
  const char*  error  = "not set";

  COR_CHECK(corTreeBinEncode(treeP, codecP, outP, &buf) == true);

  char* exact = malloc(buf.len);                                        // no slack: a read past the end is seen
  memcpy(exact, buf.buf, buf.len);
  free(buf.buf);

  CorNode* copyP = corTreeBinDecode(exact, buf.len, codecP, inP, &ka, &error);

  COR_CHECK_STR(error, NULL);
  if (COR_CHECK(copyP != NULL))
    COR_CHECK(corTreeEqual(treeP, copyP) == true);
  free(exact);

  return buf.len;
}


COR_TEST(plain)
{
  const char* textV[] = { TREE, "[]", "{}", "5", "text", "-", "null", "true", "-9223372036854775807", "9223372036854775807", "1e300", "0.1" };

  allocStart();
  for (int ix = 0; ix < 12; ix++)
    roundTrip(testTree(textV[ix]), NULL, NULL, NULL);
  allocEnd();
}


COR_TEST(floats)
{
  double floatV[] = { 0, -0.5, 3.4028234663852886e38, 3.5e38, INFINITY, -INFINITY, 1e-300 };

  allocStart();
  for (int ix = 0; ix < 7; ix++)
    roundTrip(corTreeFloat(&ka, NULL, floatV[ix]), NULL, NULL, NULL);

  CorBinBuffer buf   = { NULL, 0, 0 };
  corTreeBinEncode(corTreeFloat(&ka, NULL, NAN), NULL, NULL, &buf);
  CorNode*     nodeP = corTreeBinDecode(buf.buf, buf.len, NULL, NULL, &ka, NULL);
  COR_CHECK((nodeP != NULL) && isnan(nodeP->value.f));
  free(buf.buf);
  allocEnd();
}


COR_TEST(integerZigzag)                                                 // the smallest one too
{
  allocStart();
  roundTrip(corTreeInteger(&ka, NULL, -9223372036854775807LL - 1), NULL, NULL, NULL);
  for (int bit = 0; bit < 63; bit++)
  {
    roundTrip(corTreeInteger(&ka, NULL, 1LL << bit), NULL, NULL, NULL);
    roundTrip(corTreeInteger(&ka, NULL, -(1LL << bit)), NULL, NULL, NULL);
  }
  allocEnd();
}


COR_TEST(stringLengths)                                                 // every copy path: 0-300 bytes, as name and value, with tables and without
{
  static char text[301];
  CorBinTables out;
  CorBinTables in;

  allocStart();
  corTreeBinTablesInit(&out, 10, 1000);
  corTreeBinTablesInit(&in, 10, 1000);
  for (int len = 0; len <= 300; len++)
  {
    CorNode* treeP = corTreeObject(&ka, NULL);

    for (int ix = 0; ix < len; ix++)
      text[ix] = 'a' + ix % 23;
    text[len] = 0;
    corTreeChildAdd(treeP, corTreeString(&ka, text, text));
    roundTrip(treeP, NULL, NULL, NULL);
    roundTrip(treeP, NULL, &out, &in);
    roundTrip(treeP, NULL, &out, &in);
    COR_CHECK_INT(out.names.count, in.names.count);
  }
  corTreeBinTablesRelease(&out);
  corTreeBinTablesRelease(&in);
  allocEnd();
}


COR_TEST(tables)                                                        // names and namespaces: once each
{
  const char*  presetV[] = { "http://preset.org/" };
  CorBinTables out;
  CorBinTables in;
  CorNode*     treeP;

  allocStart();
  corTreeBinTablesInit(&out, 4, 100);
  corTreeBinTablesInit(&in, 4, 100);
  COR_CHECK(corTreeBinTablesPreload(&out, presetV, 1));
  COR_CHECK(corTreeBinTablesPreload(&in, presetV, 1));

  treeP = corTreeObject(&ka, NULL);
  corTreeChildAdd(treeP, corTreeString(&ka, "name", "http://a.org/x#Building"));
  corTreeChildAdd(treeP, corTreeString(&ka, "http://preset.org/aNameLongerThanTheThirtyNineBytesOfTheCache", "urn:ngsi-ld:Building:1"));
  corTreeChildAdd(treeP, corTreeString(&ka, "when", "2026-12-28T10:00:00Z"));                                    // ':' and no IRI: whole
  corTreeChildAdd(treeP, corTreeString(&ka, "long", "http://a.org/x#aLocalPartLongerThanTheThirtyNineBytesOfTheCache"));

  int first  = roundTrip(treeP, NULL, &out, &in);
  int second = roundTrip(treeP, NULL, &out, &in);

  COR_CHECK(second < first);
  COR_CHECK_INT(out.namespaces.count, 3);
  COR_CHECK_INT(in.namespaces.count, 3);
  COR_CHECK_INT(in.names.count, 4);

  corTreeBinTablesRelease(&out);
  corTreeBinTablesRelease(&in);
  allocEnd();
}


COR_TEST(tablesFull)                                                    // whole strings then, on both sides
{
  CorBinTables out;
  CorBinTables in;

  allocStart();
  corTreeBinTablesInit(&out, 2, 2);
  corTreeBinTablesInit(&in, 2, 2);
  for (int round = 0; round < 2; round++)
  {
    for (int ix = 0; ix < 5; ix++)
    {
      char     text[64];
      char     name[16];
      CorNode* treeP = corTreeObject(&ka, NULL);

      snprintf(text, sizeof(text), "http://host%d.org/x", ix);
      snprintf(name, sizeof(name), "n%d", ix);
      corTreeChildAdd(treeP, corTreeString(&ka, name, text));
      roundTrip(treeP, NULL, &out, &in);
    }
  }
  COR_CHECK_INT(in.namespaces.count, 2);
  COR_CHECK_INT(in.names.count, 2);

  const char* moreV[] = { "x/" };
  COR_CHECK(corTreeBinTablesPreload(&out, moreV, 1) == false);
  corTreeBinTablesRelease(&out);
  corTreeBinTablesRelease(&in);
  allocEnd();
}


COR_TEST(cacheReplacement)                                              // far more strings than the writer's cache holds
{
  CorBinTables out;
  CorBinTables in;

  allocStart();
  corTreeBinTablesInit(&out, 100, 5000);
  corTreeBinTablesInit(&in, 100, 5000);
  for (int round = 0; round < 3; round++)
  {
    CorNode* treeP = corTreeObject(&ka, NULL);

    for (int ix = 0; ix < 3000; ix++)
    {
      char name[32];
      char text[32];

      snprintf(name, sizeof(name), "%s%d", (ix % 3 == 0) ? "t" : "name", ix + 10);
      snprintf(text, sizeof(text), "urn:%d:%d", ix % 7, ix * 7 % 1000);
      corTreeChildAdd(treeP, corTreeString(&ka, name, text));
    }
    roundTrip(treeP, &codec, &out, &in);
  }
  corTreeBinTablesRelease(&out);
  corTreeBinTablesRelease(&in);
  allocEnd();
}


COR_TEST(terms)                                                         // ids of one, two and three bytes; with tables (the cache) and without
{
  int          idV[] = { 1, 239, 240, 495, 496, 4079, 4080, 65535 };
  CorBinTables out;
  CorBinTables in;

  allocStart();
  corTreeBinTablesInit(&out, 10, 10);
  corTreeBinTablesInit(&in, 10, 10);
  for (int round = 0; round < 2; round++)
  {
    for (int ix = 0; ix < 8; ix++)
    {
      char     term[8];
      CorNode* treeP = corTreeObject(&ka, NULL);

      snprintf(term, sizeof(term), "t%d", idV[ix]);
      corTreeChildAdd(treeP, corTreeString(&ka, term, term));
      corTreeChildAdd(treeP, corTreeString(&ka, "x", "y"));
      treeP->value.head->termId = 0x8000 * round;                       // the user's own: asked each time
      roundTrip(treeP, &codec, NULL, NULL);
      roundTrip(treeP, &codec, &out, &in);
    }
  }

  CorBinBuffer buf = { NULL, 0, 0 };
  CorNode*     treeP = corTreeObject(&ka, NULL);

  corTreeChildAdd(treeP, corTreeInteger(&ka, "t300", 1));
  corTreeBinEncode(treeP, &codec, NULL, &buf);
  COR_CHECK_INT(corTreeBinDecode(buf.buf, buf.len, &codec, NULL, &ka, NULL)->value.head->termId, 300);
  free(buf.buf);
  corTreeBinTablesRelease(&out);
  corTreeBinTablesRelease(&in);
  allocEnd();
}


COR_TEST(kinds)                                                         // 1-15; the member it is taken from does not travel
{
  allocStart();
  for (int kind = 0; kind <= 15; kind++)
  {
    CorBinBuffer buf   = { NULL, 0, 0 };
    CorNode*     treeP = testTree("{a:{b:1},c:[{}]}");

    if (kind != 0)
    {
      corTreeChildPrepend(treeP, corTreeInteger(&ka, "kind", kind));
      corTreeChildPrepend(treeP->value.tail->value.head, corTreeInteger(&ka, "kind", 3));
    }
    roundTrip(treeP, &codec, NULL, NULL);

    corTreeBinEncode(treeP, &codec, NULL, &buf);
    CorBinCodec noExpand = codec;
    noExpand.objectKindExpand = NULL;
    COR_CHECK_STR(testText(corTreeBinDecode(buf.buf, buf.len, &noExpand, NULL, &ka, NULL)), "{a:{b:1},c:[{}]}");
    free(buf.buf);
  }
  allocEnd();
}


COR_TEST(appended)                                                      // the buffer's contents stay
{
  CorBinBuffer buf = { NULL, 0, 0 };

  allocStart();
  corTreeBinEncode(testTree("a"), NULL, NULL, &buf);
  int first = buf.len;
  corTreeBinEncode(testTree("[b]"), NULL, NULL, &buf);
  COR_CHECK_STR(testText(corTreeBinDecode(buf.buf, first, NULL, NULL, &ka, NULL)), "a");
  COR_CHECK_STR(testText(corTreeBinDecode(&buf.buf[first], buf.len - first, NULL, NULL, &ka, NULL)), "[b]");
  free(buf.buf);
  allocEnd();
}


//
// errorOf - what the decoder says about these bytes
//
static const char* errorOf(const void* bytes, int len, CorBinTables* tablesP)
{
  const char* error = NULL;
  char*       exact = malloc((len > 0) ? len : 1);

  if (len > 0)
    memcpy(exact, bytes, len);
  COR_CHECK(corTreeBinDecode(exact, len, &codec, tablesP, &ka, &error) == NULL);
  free(exact);
  return error;
}


//
// A tag's bits: the value type, the name mode << 3, the value's flags << 5
//
COR_TEST(malformed)
{
  CorBinTables tables;
  CorBinTables full;

  allocStart();
  corTreeBinTablesInit(&tables, 5, 5);
  corTreeBinTablesInit(&full, 0, 0);

  COR_CHECK_STR(errorOf("", 0, NULL), "truncated");
  COR_CHECK_STR(errorOf("\x00", 1, NULL), "unknown value type");
  COR_CHECK_STR(errorOf("\x05\x05", 2, NULL), "bytes after the tree");
  COR_CHECK_STR(errorOf("\xe2", 1, NULL), "truncated");                                                          // an integer's varint
  COR_CHECK_STR(errorOf("\xe2\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\x01", 13, NULL), "bad varint");
  COR_CHECK_STR(errorOf("\x23\x00\x00\x00", 4, NULL), "truncated");                                              // a float32
  COR_CHECK_STR(errorOf("\x03\x00\x00\x00\x00\x00\x00\x00", 8, NULL), "truncated");                              // a double
  COR_CHECK_STR(errorOf("\x01", 1, NULL), "truncated");                                                          // a string: its namespace
  COR_CHECK_STR(errorOf("\x01\x00", 2, NULL), "truncated");                                                      // its length
  COR_CHECK_STR(errorOf("\x01\x00\x05" "ab\x00", 6, NULL), "string runs past the end");
  COR_CHECK_STR(errorOf("\x01\x00\x02" "abc", 6, NULL), "string without its NUL");
  COR_CHECK_STR(errorOf("\x01\x00\x03" "a\x00" "b\x00", 7, NULL), "string with a NUL inside");
  COR_CHECK_STR(errorOf("\x01\x01\x01" "/\x00\x01" "a\x00", 8, NULL), "a namespace, and no tables");
  COR_CHECK_STR(errorOf("\x01\x01\x05" "/", 4, &tables), "string runs past the end");                            // a new namespace
  COR_CHECK_STR(errorOf("\x01\x01\x01" "/\x00\x01" "a\x00", 8, &full), "a new namespace, and the table is full");
  COR_CHECK_STR(errorOf("\x01\x02\x01" "a\x00", 5, &tables), "namespace index out of range");
  COR_CHECK_STR(errorOf("\x01\x01\x01" "/\x00\x05" "a\x00", 8, &tables), "string runs past the end");            // its local part
  COR_CHECK_STR(errorOf("\x21", 1, NULL), "truncated");                                                          // a term
  COR_CHECK_STR(errorOf("\x21\x09", 2, NULL), "unknown core-term id");
  COR_CHECK_STR(errorOf("\x21\xf0", 2, NULL), "truncated");
  COR_CHECK_STR(errorOf("\x21\xff\x01", 3, NULL), "truncated");
  COR_CHECK_STR(errorOf("\x0d\x09", 2, NULL), "unknown core-term id");                                           // a term as name
  COR_CHECK_STR(errorOf("\x1d\x00", 2, NULL), "name index out of range");
  COR_CHECK_STR(errorOf("\x1d\x00", 2, &tables), "name index out of range");
  COR_CHECK_STR(errorOf("\x15", 1, NULL), "truncated");                                                          // a new name
  COR_CHECK_STR(errorOf("\xe6", 1, NULL), "truncated");                                                          // an object's kind byte
  COR_CHECK_STR(errorOf("\x06", 1, NULL), "truncated");                                                          // its length
  COR_CHECK_STR(errorOf("\x06\x02\x05", 3, NULL), "container runs past the end");
  COR_CHECK_STR(errorOf("\x06\x01\x05", 3, NULL), "an unnamed object member");
  COR_CHECK_STR(errorOf("\x07\x05\x15\x00\x01" "a\x00", 7, NULL), "a named array element");
  COR_CHECK_STR(errorOf("\x07\x01\x07", 3, NULL), "truncated");                                                  // a child, past its container

  corTreeBinTablesRelease(&tables);
  corTreeBinTablesRelease(&full);
  allocEnd();
}


COR_TEST(everyByteCutAndChanged)                                        // no read past the end, whatever the bytes
{
  CorBinBuffer buf = { NULL, 0, 0 };

  allocStart();
  corTreeBinEncode(testTree(TREE), NULL, NULL, &buf);
  for (int len = 0; len < buf.len; len++)
  {
    COR_CHECK(errorOf(buf.buf, len, NULL) != NULL);
    corAllocBufferReset(&ka, true);
  }

  if (COR_CHECK(buf.len > 0) == false)
    return;

  char* exact = malloc(buf.len);
  for (int at = 0; at < buf.len; at++)
  {
    for (int byte = 0; byte < 256; byte++)
    {
      CorBinTables tables;
      const char*  error;

      memcpy(exact, buf.buf, buf.len);
      exact[at] = (char) byte;
      corTreeBinTablesInit(&tables, 4, 4);
      COR_CHECK((corTreeBinDecode(exact, buf.len, &codec, &tables, &ka, &error) == NULL) == (error != NULL));
      corTreeBinTablesRelease(&tables);
      corAllocBufferReset(&ka, true);
    }
  }
  free(exact);
  free(buf.buf);
  allocEnd();
}


static CorNode* nested(int depth)                                       // depth arrays, one in the other
{
  CorNode* outerP = corTreeArray(&ka, NULL);
  CorNode* atP    = outerP;

  while (--depth > 0)
  {
    CorNode* innerP = corTreeArray(&ka, NULL);

    corTreeChildAdd(atP, innerP);
    atP = innerP;
  }
  return outerP;
}


COR_TEST(depth)                                                         // what is written can be read - or is not written
{
  allocStart();
  roundTrip(nested(257), NULL, NULL, NULL);

  CorBinBuffer buf = { NULL, 0, 0 };
  COR_CHECK(corTreeBinEncode(nested(258), NULL, NULL, &buf) == false);
  free(buf.buf);
  allocEnd();
}


COR_TEST(nestedTooDeep)
{
  char        deep[900];
  int         len   = 0;

  for (int ix = 0; ix < 300; ix++)
  {
    int rest = (300 - ix - 1) * 3;

    deep[len++] = 0x07;
    deep[len++] = (char) ((rest & 0x7F) | 0x80);
    deep[len++] = (char) (rest >> 7);
  }
  allocStart();
  COR_CHECK_STR(errorOf(deep, len, NULL), "nested too deep");
  allocEnd();
}


static void* longNamespace(void* arg)
{
  CorBinTables out;
  CorBinTables in;
  int          len  = 400 * 1024;
  char*        text = malloc(len + 1);

  (void) arg;
  memset(text, 'a', len);
  memcpy(text, "http://", 7);
  memcpy(&text[len - 2], "/x", 3);

  corTreeBinTablesInit(&out, 10, 10);
  corTreeBinTablesInit(&in, 10, 10);
  roundTrip(corTreeString(&ka, NULL, text), NULL, &out, &in);
  roundTrip(corTreeString(&ka, NULL, text), NULL, &out, &in);
  corTreeBinTablesRelease(&out);
  corTreeBinTablesRelease(&in);
  free(text);
  return NULL;
}


COR_TEST(longNamespaceOnASmallStack)                                    // a coroutine has 256 KiB: the namespace is not copied to the stack
{
  pthread_attr_t attr;
  pthread_t      tid;

  allocStart();
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 256 * 1024);
  pthread_create(&tid, &attr, longNamespace, NULL);
  pthread_join(tid, NULL);
  allocEnd();
}


#if defined(__linux__)    // mocks
static int left = 0;                                                    // blocks until there is no memory

static void* mallocUntil(size_t size)           { return (left-- > 0) ? __real_malloc(size) : NULL; }
static void* callocUntil(size_t n, size_t size) { return (left-- > 0) ? __real_calloc(n, size) : NULL; }
static void* reallocUntil(void* p, size_t size) { return (left-- > 0) ? __real_realloc(p, size) : NULL; }


COR_TEST(noRoomForTheTables)
{
  for (int blocks = 0; blocks <= 4; blocks++)
  {
    CorBinTables tables;

    memset(&tables, 0xA5, sizeof(tables));                              // the caller's: on its stack, never cleared
    left       = blocks;
    callocMock = callocUntil;
    COR_CHECK_INT(corTreeBinTablesInit(&tables, 10, 10), blocks == 4);
    callocMock = NULL;
    corTreeBinTablesRelease(&tables);
  }
}


COR_TEST(noRoomToEncode)                                                // false, or - the cache, a table entry - the same tree in more bytes
{
  allocStart();
  CorNode* treeP = testTree("{a:text,b:[1000,0.1,0.5,{c:urn/x}],d:true}");

  corTreeChildAdd(treeP, corTreeString(&ka, "id", "http://a.org/x"));
  corTreeChildAdd(treeP, corTreeString(&ka, "t300", "t5000"));
  corTreeChildAdd(treeP, corTreeString(&ka, "aNameLongerThanTheThirtyNineBytesOfTheCache", "a value longer than the thirty-nine bytes of the cache"));

  for (int withTables = 0; withTables < 2; withTables++)
  {
    for (int blocks = 0; blocks < 20; blocks++)
    {
      CorBinTables tables;
      CorBinBuffer buf = { NULL, 0, 0 };

      corTreeBinTablesInit(&tables, 10, 10);
      left        = blocks;
      callocMock  = callocUntil;
      mallocMock  = mallocUntil;
      reallocMock = reallocUntil;
      bool ok = corTreeBinEncode(treeP, &codec, withTables ? &tables : NULL, &buf);
      callocMock  = NULL;
      mallocMock  = NULL;
      reallocMock = NULL;
      if ((withTables == 0) || (blocks == 0))
        COR_CHECK_INT(ok, blocks >= 1);
      corTreeBinTablesRelease(&tables);
      free(buf.buf);
    }
  }
  allocEnd();
}


static void* noRealloc(void* p, size_t size)
{
  (void) p;
  (void) size;
  return NULL;
}


COR_TEST(theBufferFullAtEveryByte)                                      // every put function refused
{
  CorBinBuffer whole = { NULL, 0, 0 };

  allocStart();
  CorNode* treeP = testTree("{a:text,b:[1000,0.1,0.5,{c:urn/x}],d:true,t300:t5000,t1:t2,kind:12}");
  CorNode* longP = corTreeArray(&ka, "long");

  corTreeChildAdd(treeP, corTreeString(&ka, "id", "http://a.org/x"));
  corTreeChildAdd(treeP, corTreeString(&ka, "id2", "http://a.org/y"));
  corTreeChildAdd(treeP, longP);
  for (int ix = 0; ix < 200; ix++)
    corTreeChildAdd(longP, corTreeNull(&ka, NULL));
  corTreeBinEncode(treeP, &codec, NULL, &whole);

  for (int withTables = 0; withTables < 2; withTables++)
  {
    for (int size = 1; size < whole.len + 60; size++)
    {
      CorBinTables tables;
      CorBinBuffer buf = { malloc(size), 0, size };

      corTreeBinTablesInit(&tables, 10, 10);
      reallocMock = noRealloc;
      bool ok = corTreeBinEncode(treeP, &codec, withTables ? &tables : NULL, &buf);
      reallocMock = NULL;
      if (size < 100)
        COR_CHECK(ok == false);
      COR_CHECK(buf.len <= size);
      corTreeBinTablesRelease(&tables);
      free(buf.buf);
    }
  }
  free(whole.buf);
  allocEnd();
}


COR_TEST(noRoomForATermOrAnIndex)                                       // nothing before them asks for more than they need
{
  CorBinTables tables;
  char         bufV[8];

  allocStart();
  corTreeBinTablesInit(&tables, 10, 10);

  CorNode* termP  = corTreeInteger(&ka, "t300", 1);
  CorNode* indexP = corTreeInteger(&ka, "x", 1);
  CorNode* kindP  = testTree("{kind:12}");

  for (int round = 0; round < 2; round++)                               // the second time the name is in the table
  {
    for (int size = 1; size <= 3; size++)
    {
      CorBinBuffer buf = { bufV, 0, size };

      reallocMock = noRealloc;
      COR_CHECK(corTreeBinEncode(termP, &codec, &tables, &buf) == false);
      buf.len = 0;
      COR_CHECK(corTreeBinEncode(indexP, &codec, &tables, &buf) == false);
      buf.len = 0;
      COR_CHECK_INT(corTreeBinEncode(kindP, &codec, &tables, &buf), size == 3);
      reallocMock = NULL;
    }

    CorBinBuffer whole = { NULL, 0, 0 };
    COR_CHECK(corTreeBinEncode(indexP, &codec, &tables, &whole));
    free(whole.buf);
  }
  corTreeBinTablesRelease(&tables);
  allocEnd();
}
#endif  // mocks


//
// sameHash - another string of eight characters, that the writer's cache gives the same hash
//
// Its hash of eight bytes w is x ^ (x >> 32), x = (seed ^ w) * m, with the last bit set to 1: two hashes that differ in that
// bit only become one. Every step can be undone.
//
static bool sameHash(const char* s, char* otherV)
{
  uint64_t seed    = 0x9E3779B97F4A7C15ull ^ 8;
  uint64_t m       = 0xFF51AFD7ED558CCDull;
  uint64_t inverse = m;
  uint64_t w;

  for (int ix = 0; ix < 6; ix++)
    inverse *= 2 - m * inverse;

  memcpy(&w, s, 8);
  uint64_t h = (seed ^ w) * m;
  h = (h ^ (h >> 32)) ^ 1;
  w = ((h ^ (h >> 32)) * inverse) ^ seed;
  memcpy(otherV, &w, 8);
  otherV[8] = 0;

  return strlen(otherV) == 8;
}


COR_TEST(equalHashes)                                                   // two strings, not one
{
  int pairs = 0;

  allocStart();
  for (int ix = 0; ix < 20; ix++)
  {
    CorBinTables out;
    CorBinTables in;
    char         s[16];
    char         other[16];

    snprintf(s, sizeof(s), "string%02d", ix);
    if (sameHash(s, other) == false)
      continue;

    ++pairs;
    corTreeBinTablesInit(&out, 10, 10);
    corTreeBinTablesInit(&in, 10, 10);

    CorNode* treeP = corTreeObject(&ka, NULL);
    corTreeChildAdd(treeP, corTreeString(&ka, s, other));
    corTreeChildAdd(treeP, corTreeString(&ka, other, s));
    roundTrip(treeP, NULL, &out, &in);
    corTreeBinTablesRelease(&out);
    corTreeBinTablesRelease(&in);
  }
  COR_CHECK(pairs > 0);
  allocEnd();
}


#if defined(__linux__)    // mocks
static size_t asked = 0;

static void* reallocAsked(void* p, size_t size)
{
  (void) p;
  asked = size;
  return NULL;
}


COR_TEST(bufferPastTwoGigabytes)                                        // refused, not a loop without end
{
  static char  text[4096];
  CorBinBuffer buf = { NULL, 0x7FFFFF00, 0x7FFFFF00 };

  allocStart();
  memset(text, 'x', sizeof(text) - 1);
  reallocMock = reallocAsked;
  COR_CHECK(corTreeBinEncode(testTree("5"), NULL, NULL, &buf) == false);
  COR_CHECK_INT(asked, 0x7FFFFFFF);

  asked = 0;
  buf.len = 0x7FFFFFFF - 1;                                             // the tag fits, the string does not
  buf.size = 0x7FFFFFFF;
  buf.buf  = NULL;
  reallocMock = NULL;
  buf.buf = malloc(0x7FFFFFFF);
  if (buf.buf != NULL)
  {
    COR_CHECK(corTreeBinEncode(corTreeString(&ka, NULL, text), NULL, NULL, &buf) == false);
    free(buf.buf);
  }
  allocEnd();
}


COR_TEST(noRoomToDecode)
{
  CorBinBuffer buf = { NULL, 0, 0 };
  CorBinTables out;

  allocStart();
  corTreeBinTablesInit(&out, 10, 10);
  corTreeBinEncode(corTreeString(&ka, NULL, "http://a.org/x"), NULL, &out, &buf);

  for (int blocks = 0; blocks <= 4; blocks++)
  {
    CorBinTables in;
    CorAlloc     smallKa;
    char         smallBuf[8];
    const char*  error = NULL;

    corAllocBufferInit(&smallKa, smallBuf, sizeof(smallBuf), 32, NULL, "test");         // a buffer of its own for each: calloc
    corTreeBinTablesInit(&in, 10, 10);
    left       = blocks;
    callocMock = callocUntil;
    mallocMock = mallocUntil;
    CorNode* nodeP = corTreeBinDecode(buf.buf, buf.len, NULL, &in, &smallKa, &error);
    callocMock = NULL;
    mallocMock = NULL;

    COR_CHECK_INT(nodeP != NULL, blocks >= 3);                          // the node, the table's copy, the joined string
    if (nodeP != NULL)
      COR_CHECK_STR(nodeP->value.s, "http://a.org/x");
    else
      COR_CHECK(error != NULL);
    corTreeBinTablesRelease(&in);
    corAllocBufferReset(&smallKa, false);
  }

  CorNode* nodeP = corTreeBinDecode("\x45", 1, NULL, NULL, NULL, NULL);   // no allocator: malloc
  COR_CHECK((nodeP != NULL) && (nodeP->type == CorNull));
  free(nodeP);
  corTreeBinTablesRelease(&out);
  free(buf.buf);
  allocEnd();
}
#endif  // mocks


COR_TEST(noString)                                                      // corTreeString(kaP, name, NULL): travels as null
{
  CorBinBuffer buf = { NULL, 0, 0 };
  CorBinTables tables;

  allocStart();
  corTreeBinTablesInit(&tables, 10, 10);
  COR_CHECK(corTreeBinEncode(corTreeString(&ka, NULL, NULL), &codec, &tables, &buf) == true);

  CorNode* nodeP = corTreeBinDecode(buf.buf, buf.len, NULL, NULL, &ka, NULL);
  COR_CHECK((nodeP != NULL) && (nodeP->type == CorNull));
  corTreeBinTablesRelease(&tables);
  free(buf.buf);
  allocEnd();
}
