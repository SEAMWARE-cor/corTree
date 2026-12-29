//
// FILE            corTreeCloneTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#define _DEFAULT_SOURCE                 // setenv

#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corTree/corTreeClone.h"
#include "corTree/corTreeFree.h"

#include "mocks.h"                      // mallocMock, callocMock
#include "testTree.h"                   // testTree, testText

#define TREE "{s:text,e:-,i:-5,f:0.25,t:true,n:null,a:[1,[2,{x:3}]],o:{p:{}}}"


#if defined(__linux__)    // mocks
static int left = 0;                    // blocks until malloc fails

static void* mallocUntil(size_t size)
{
  return (left-- > 0) ? __real_malloc(size) : NULL;
}

static void* callocUntil(size_t n, size_t size)
{
  return (left-- > 0) ? __real_calloc(n, size) : NULL;
}
#endif  // mocks


static void cloneCheck(CorAlloc* kaP)
{
  testAllocP = NULL;

  CorNode* treeP = testTree(TREE);

  treeP->value.head->flags       = 5;
  treeP->value.tail->kind        = 3;
  treeP->value.tail->termId      = 300;

  CorNode* cloneP = corTreeClone(kaP, treeP);

  COR_CHECK_STR(testText(cloneP), TREE);
  COR_CHECK_INT(cloneP->value.head->flags, 5);
  COR_CHECK_INT(cloneP->value.tail->kind, 3);
  COR_CHECK_INT(cloneP->value.tail->termId, 300);
  COR_CHECK(cloneP->value.head->value.s != treeP->value.head->value.s);
  COR_CHECK(cloneP->value.head->name != treeP->value.head->name);

  corTreeFree(treeP);
  COR_CHECK_STR(testText(cloneP), TREE);                                // nothing shared with the original

  CorNode* noStringP = corTreeClone(kaP, corTreeString(&testArena, "n", NULL));
  COR_CHECK_STR(noStringP->value.s, NULL);

  if (kaP == NULL)
  {
    corTreeFree(cloneP);
    corTreeFree(noStringP);
  }
}


COR_TEST(toTheTreeHeap)
{
  cloneCheck(NULL);
}


COR_TEST(toAnAllocator)
{
  CorAlloc ka;
  char     buf[256];

  corAllocBufferInit(&ka, buf, sizeof(buf), 2048, NULL, "test");
  cloneCheck(&ka);
  corAllocBufferReset(&ka, false);
}


COR_TEST(noType)
{
  CorAlloc ka;
  char     buf[256];
  CorNode* nodeP = corTreeNull(testAllocP, "x");

  nodeP->type = CorNone;
  corAllocBufferInit(&ka, buf, sizeof(buf), 2048, NULL, "test");
  COR_CHECK(corTreeClone(&ka, nodeP) == NULL);
}


#if defined(__linux__)    // mocks
COR_TEST(outOfMemory)                                                   // at every allocation in turn; valgrind sees what is not freed
{
  const char* treeV[] = { "{a:1,b:[2,3],c:{d:4}}", "[1,[2],{a:b}]", "x" };

  setenv("COR_TREE_HEAP", "malloc", 1);

  for (int ix = 0; ix < 3; ix++)
  {
    CorNode* treeP = testTree(treeV[ix]);
    CorNode* cloneP;
    int      blocks = 0;

    do
    {
      left       = blocks++;
      mallocMock = mallocUntil;
      cloneP     = corTreeClone(NULL, treeP);
      mallocMock = NULL;
    } while ((cloneP == NULL) && (blocks < 20));

    COR_CHECK_INT(blocks - 1, (ix == 2) ? 1 : (ix == 1) ? 6 : 7);
    COR_CHECK_STR(testText(cloneP), treeV[ix]);
    corTreeFree(cloneP);

    blocks = 0;
    do
    {
      left       = blocks++;
      mallocMock = mallocUntil;
      cloneP     = corTreeCloneMarked(NULL, treeP, 1, NULL, NULL);
      mallocMock = NULL;
    } while ((cloneP == NULL) && (blocks < 20));

    COR_CHECK_STR(testText(cloneP), treeV[ix]);
    corTreeFree(cloneP);
  }
}


COR_TEST(noRoomInTheAllocator)
{
  const char* treeV[] = { "{a:1,b:[2,3],c:{d:4}}", "[1,[2],{a:b}]", "x" };

  for (int ix = 0; ix < 3; ix++)
  {
    CorNode* treeP = testTree(treeV[ix]);

    for (left = 0; left < 9; left++)
    {
      CorAlloc ka;
      char     buf[16];
      int      blocks = left;
      CorNode* cloneP;

      corAllocBufferInit(&ka, buf, sizeof(buf), 48, NULL, "test");      // every node has a buffer of its own: calloc
      callocMock = callocUntil;
      mallocMock = mallocUntil;
      cloneP     = corTreeClone(&ka, treeP);
      callocMock = NULL;
      mallocMock = NULL;
      if ((blocks == 0) || (blocks == 8))                               // no room at all, room for all
        COR_CHECK_INT(cloneP != NULL, blocks == 8);
      if (cloneP != NULL)
        COR_CHECK_STR(testText(cloneP), treeV[ix]);
      corAllocBufferReset(&ka, false);
      left = blocks;
    }
  }
}
#endif  // mocks


static int marked = 0;

static void mark(CorAlloc* kaP, CorNode* copyP, CorNode* origP, void* ctx)
{
  corTreeChildAdd(copyP, corTreeInteger(kaP, (const char*) ctx, origP->kind));
  ++marked;
}


COR_TEST(cloneMarked)
{
  CorNode* treeP = testTree("{a:{x:1},b:{y:2},c:[{z:3}],d:4}");

  testChild(treeP, 0)->flags  = 0x81;
  testChild(treeP, 1)->kind   = 9;
  testChild(treeP, 1)->termId = 77;
  testChild(treeP, 3)->flags  = 0x01;                                   // no container: a plain clone

  CorNode* cloneP = corTreeCloneMarked(NULL, treeP, 0x01, mark, (void*) "m");

  COR_CHECK_STR(testText(cloneP), "{a:{x:1,m:0},b:{y:2,m:9},c:[{z:3}],d:4}");
  COR_CHECK_INT(marked, 2);
  COR_CHECK_INT(testChild(cloneP, 0)->flags, 0x80);
  COR_CHECK_INT(testChild(cloneP, 1)->kind, 0);
  COR_CHECK_INT(testChild(cloneP, 1)->termId, 77);
  corTreeFree(cloneP);
}
