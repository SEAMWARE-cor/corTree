//
// FILE            corTreeBuilderTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corTree/corTreeBuilder.h"
#include "corTree/corTreeFree.h"        // corTreeFree

#include "mocks.h"                      // mallocMock, callocMock
#include "testTree.h"                   // testTree, testText


#if defined(__linux__)    // mocks
static void* noMemory(size_t size)
{
  (void) size;
  return NULL;
}


static void* noMemoryForMuch(size_t size)
{
  return (size > 10000) ? NULL : __real_malloc(size);
}


static void* noMemoryZeroed(size_t n, size_t size)
{
  (void) n;
  (void) size;
  return NULL;
}
#endif  // mocks


static void nodesCheck(CorAlloc* kaP)
{
  CorNode* nodeV[7] = { corTreeObject(kaP, "n"), corTreeArray(kaP, "n"), corTreeString(kaP, "n", "text"), corTreeInteger(kaP, "n", -7),
                        corTreeFloat(kaP, "n", 0.5), corTreeBoolean(kaP, "n", true), corTreeNull(kaP, "n") };
  const char* textV[7] = { "{}", "[]", "text", "-7", "0.5", "true", "null" };

  for (int ix = 0; ix < 7; ix++)
  {
    COR_CHECK_STR(nodeV[ix]->name, "n");
    COR_CHECK_STR(testText(nodeV[ix]), textV[ix]);
    COR_CHECK_INT(nodeV[ix]->flags + nodeV[ix]->kind + nodeV[ix]->termId, 0);
    COR_CHECK(nodeV[ix]->next == NULL);
    COR_CHECK_INT((size_t) nodeV[ix] % 8, 0);
    if (kaP == NULL)
      corTreeFree(nodeV[ix]);
  }
}


COR_TEST(nodesOnTheTreeHeap)
{
  nodesCheck(NULL);
}


COR_TEST(nodesFromAnAllocator)
{
  CorAlloc ka;
  char     buf[1024];

  corAllocBufferInit(&ka, buf, sizeof(buf), 1024, NULL, "test");
  nodesCheck(&ka);
  corAllocBufferReset(&ka, false);
}


COR_TEST(noName)
{
  CorNode* nodeV[7] = { corTreeObject(NULL, NULL), corTreeArray(NULL, NULL), corTreeString(NULL, NULL, NULL), corTreeInteger(NULL, NULL, 1),
                        corTreeFloat(NULL, NULL, 1), corTreeBoolean(NULL, NULL, false), corTreeNull(NULL, NULL) };

  COR_CHECK_STR(nodeV[2]->value.s, NULL);
  for (int ix = 0; ix < 7; ix++)
  {
    COR_CHECK_STR(nodeV[ix]->name, NULL);
    corTreeFree(nodeV[ix]);
  }
}


#if defined(__linux__)    // mocks
COR_TEST(outOfMemory)
{
  static char name[2001];                                               // over 1024 bytes: malloc's, not the tree heap's

  memset(name, 'n', 2000);
  corTreeFree(corTreeObject(NULL, name));                                  // the tree heap is there
  mallocMock = noMemory;

  COR_CHECK(corTreeObject(NULL, name) == NULL);
  COR_CHECK(corTreeArray(NULL, name) == NULL);
  COR_CHECK(corTreeString(NULL, name, "a") == NULL);
  COR_CHECK(corTreeInteger(NULL, name, 1) == NULL);
  COR_CHECK(corTreeFloat(NULL, name, 1) == NULL);
  COR_CHECK(corTreeBoolean(NULL, name, true) == NULL);
  COR_CHECK(corTreeNull(NULL, name) == NULL);
}


COR_TEST(noRoomForALongString)                                          // a value over 16 KiB is replaced
{
  static char value[20001];

  memset(value, 'v', 20000);
  corTreeFree(corTreeString(NULL, "a", "b"));
  mallocMock = noMemoryForMuch;

  CorNode* nodeP = corTreeString(NULL, "a", value);

  if (COR_CHECK(nodeP != NULL))
  {
    COR_CHECK_STR(nodeP->value.s, "too big string");
    mallocMock = NULL;
    corTreeFree(nodeP);
  }
}


COR_TEST(noRoomForALongName)                                            // a name cannot be replaced
{
  static char name[20001];
  CorAlloc    ka;
  char        buf[256];

  memset(name, 'n', 20000);
  corAllocBufferInit(&ka, buf, sizeof(buf), 1024, NULL, "test");
  callocMock = noMemoryZeroed;
  mallocMock = noMemory;

  COR_CHECK(corTreeString(&ka, name, "a") == NULL);
  COR_CHECK(corTreeString(NULL, name, "a") == NULL);
}
#endif  // mocks


COR_TEST(childRemove)
{
  CorNode* treeP = testTree("[a,b,c]");
  CorNode* aP    = testChild(treeP, 0);
  CorNode* bP    = testChild(treeP, 1);
  CorNode* cP    = testChild(treeP, 2);

  COR_CHECK(corTreeChildRemove(treeP, bP) == bP);
  COR_CHECK(bP->next == NULL);
  COR_CHECK_STR(testText(treeP), "[a,c]");
  COR_CHECK(corTreeChildRemove(treeP, bP) == NULL);                     // not there
  COR_CHECK(corTreeChildRemove(treeP, cP) == cP);
  COR_CHECK_STR(testText(treeP), "[a]");
  corTreeChildAdd(treeP, bP);
  COR_CHECK_STR(testText(treeP), "[a,b]");
  COR_CHECK(corTreeChildRemove(treeP, aP) == aP);
  COR_CHECK(corTreeChildRemove(treeP, bP) == bP);
  COR_CHECK((treeP->value.head == NULL) && (treeP->value.tail == NULL));
}


COR_TEST(childAddSorted)
{
  const char* nameV[] = { "m", "b", "z", "ma", "m", "\303\261", "a", "bb", "" };
  CorNode*    upP     = corTreeObject(testAllocP, NULL);
  CorNode*    downP   = corTreeObject(testAllocP, NULL);

  for (int ix = 0; ix < 9; ix++)
  {
    corTreeChildAddSorted(upP, corTreeInteger(testAllocP, nameV[ix], ix));
    corTreeChildAddSortedReverse(downP, corTreeInteger(testAllocP, nameV[ix], ix));
  }

  COR_CHECK_STR(testText(upP), "{:8,a:6,b:1,bb:7,m:4,m:0,ma:3,z:2,\303\261:5}");       // bytes, unsigned: as strcmp
  COR_CHECK_STR(testText(downP), "{\303\261:5,z:2,ma:3,m:4,m:0,bb:7,b:1,a:6,:8}");
}
