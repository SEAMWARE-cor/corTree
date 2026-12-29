//
// FILE            corTreeHeapTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#define _DEFAULT_SOURCE                 // setenv

#include <pthread.h>                    // pthread_create, pthread_join
#include <sys/mman.h>                   // MAP_FAILED

#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corTree/corTreeFree.h"
#include "corTree/corTreeHeap.h"

#include "mocks.h"                      // mmapMock, mallocMock, pthread_key_createMock
#include "testTree.h"                   // testTree

#if defined(__SANITIZE_ADDRESS__)
#define HEAP false                      // every block is malloc's
#else
#define HEAP (getenv("COR_TREE_HEAP") == NULL)
#endif

#define HEAP_ONLY() do { COR_CHECK(true); if (HEAP == false) return; } while (0)


COR_TEST(blocks)                                                        // every size: aligned, its own, and used again
{
  for (int size = 1; size <= 1100; size++)
  {
    char* v[40];

    for (int ix = 0; ix < 40; ix++)
    {
      v[ix] = corTreeHeapAlloc(size);
      COR_CHECK_INT((size_t) v[ix] % 8, 0);
      memset(v[ix], ix, size);
    }
    for (int ix = 0; ix < 40; ix++)
    {
      COR_CHECK((v[ix][0] == ix) && (v[ix][size - 1] == ix));
      corTreeHeapFree(v[ix]);
    }
  }
}


COR_TEST(freedBlocksAreUsedAgain)
{
  static void* v[5000];

  HEAP_ONLY();

  for (int ix = 0; ix < 5000; ix++)
    v[ix] = corTreeHeapAlloc(40);

  uint64_t bytes = corTreeHeapBytes();

  COR_CHECK(bytes >= 5000 * 40);
  for (int round = 0; round < 3; round++)
  {
    for (int ix = 0; ix < 5000; ix++)
      corTreeHeapFree(v[ix]);
    for (int ix = 0; ix < 5000; ix++)
      v[ix] = corTreeHeapAlloc(40);
  }
  COR_CHECK_INT(corTreeHeapBytes(), bytes);
}


static void* v[4][3000];

static void* threadAlloc(void* arg)
{
  void** tV = v[(long) arg];

  for (int ix = 0; ix < 3000; ix++)
  {
    tV[ix] = corTreeHeapAlloc(24 + ix % 5 * 8);
    *(void**) tV[ix] = tV[ix];
  }
  return NULL;
}


static void threads(void)
{
  pthread_t tidV[4];

  for (long ix = 0; ix < 4; ix++)
    pthread_create(&tidV[ix], NULL, threadAlloc, (void*) ix);
  for (int ix = 0; ix < 4; ix++)
    pthread_join(tidV[ix], NULL);

  for (int thread = 0; thread < 4; thread++)
  {
    for (int ix = 0; ix < 3000; ix++)
      COR_CHECK(*(void**) v[thread][ix] == v[thread][ix]);              // no block given twice
  }

  for (int thread = 0; thread < 4; thread++)
  {
    for (int ix = 0; ix < 3000; ix++)
      corTreeHeapFree(v[thread][ix]);
  }
}


COR_TEST(aThreadThatEndsGivesItsBlocksBack)
{
  threads();

  uint64_t bytes = corTreeHeapBytes();

  for (int round = 0; round < 10; round++)
    threads();
  COR_CHECK(corTreeHeapBytes() <= bytes + 5 * 4 * 16384);               // not ten times as much
}


COR_TEST(treeFree)                                                      // every node of it
{
  testAllocP = NULL;
  corTreeFree(testTree("a"));
  HEAP_ONLY();                                                          // the sanitizer and valgrind see it by themselves

  corTreeFree(testTree("{a:1,b:[x,{c:null}]}"));

  uint64_t bytes = corTreeHeapBytes();

  for (int ix = 0; ix < 5000; ix++)
    corTreeFree(testTree("{a:1,b:[x,{c:null}]}"));
  COR_CHECK_INT(corTreeHeapBytes(), bytes);
}


COR_TEST(byMalloc)
{
  setenv("COR_TREE_HEAP", "malloc", 1);
  corTreeHeapFree(corTreeHeapAlloc(40));
  COR_CHECK_INT(corTreeHeapBytes(), 0);
}


#if defined(__linux__)    // mocks
static int    mapCalls = 0;
static size_t mapMax   = 0;                                             // mmap: refused above this; 0: always

static void* mmapUpTo(void* p, size_t size, int prot, int flags, int fd, off_t offset)
{
  ++mapCalls;
  return (size > mapMax) ? MAP_FAILED : __real_mmap(p, size, prot, flags, fd, offset);
}


COR_TEST(noAddresses)                                                   // malloc then
{
  HEAP_ONLY();

  mmapMock = mmapUpTo;
  corTreeHeapFree(corTreeHeapAlloc(40));
  COR_CHECK_INT(mapCalls, 2 * 9);                                       // 64 GiB, 32, ... 256 MiB
  COR_CHECK_INT(corTreeHeapBytes(), 0);
}


static void* mallocNoted(size_t size)
{
  ++mapCalls;
  return __real_malloc(size);
}


COR_TEST(theRangeFull)                                                  // 256 MiB of it: malloc from there on
{
  HEAP_ONLY();

  mapMax   = 256 << 20;
  mmapMock = mmapUpTo;
  for (int ix = 0; ix < 16384 * 16; ix++)
    corTreeHeapAlloc(1024);
  COR_CHECK_INT(corTreeHeapBytes(), 256 << 20);

  mapCalls   = 0;
  mallocMock = mallocNoted;
  corTreeHeapFree(corTreeHeapAlloc(1024));
  COR_CHECK_INT(mapCalls, 1);
  COR_CHECK_INT(corTreeHeapBytes(), 256 << 20);
}


static int noKey(pthread_key_t* keyP, void (*fn)(void*))
{
  (void) keyP;
  (void) fn;
  return 11;
}


COR_TEST(noThreadExitHook)
{
  pthread_key_createMock = noKey;
  void* blockP = corTreeHeapAlloc(40);

  COR_CHECK(blockP != NULL);
  corTreeHeapFree(blockP);
}
#endif  // mocks
