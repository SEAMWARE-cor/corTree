//
// FILE            corTreeSortTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corTree/corTreeArraySort.h"
#include "corTree/corTreeDuplicateMembersRemove.h"
#include "corTree/corTreeSort.h"
#include "corTree/corTreeStringArraySort.h"
#include "corTree/corTreeStringArraySortedInsert.h"

#include "testTree.h"                   // testTree, testText


static const char* sorted(const char* text)
{
  CorNode* treeP = testTree(text);

  corTreeSort(treeP);
  return testText(treeP);
}


static const char* arraySorted(const char* text)
{
  CorNode* treeP = testTree(text);

  corTreeArraySort(treeP);
  return testText(treeP);
}


COR_TEST(objectMembers)
{
  COR_CHECK_STR(sorted("{}"), "{}");
  COR_CHECK_STR(sorted("{a:1}"), "{a:1}");
  COR_CHECK_STR(sorted("{a:1,b:2,c:3}"), "{a:1,b:2,c:3}");
  COR_CHECK_STR(sorted("{c:3,b:2,a:1}"), "{a:1,b:2,c:3}");
  COR_CHECK_STR(sorted("{b:2,d:4,a:1,c:3}"), "{a:1,b:2,c:3,d:4}");
  COR_CHECK_STR(sorted("{a:1,d:4,b:2,c:3}"), "{a:1,b:2,c:3,d:4}");
  COR_CHECK_STR(sorted("{b:{z:1,y:2},a:[3,1,{n:1,m:2}]}"), "{a:[3,1,{m:2,n:1}],b:{y:2,z:1}}");   // an array keeps its order
  COR_CHECK_STR(sorted("5"), "5");
}


COR_TEST(everyOrderOfFive)                                              // 120 of them
{
  for (int n = 0; n < 5 * 5 * 5 * 5 * 5; n++)
  {
    int  digitV[5] = { n % 5, n / 5 % 5, n / 25 % 5, n / 125 % 5, n / 625 % 5 };
    int  mask      = 0;
    char text[64];

    for (int ix = 0; ix < 5; ix++)
      mask |= 1 << digitV[ix];
    if (mask != 31)
      continue;

    snprintf(text, sizeof(text), "{%c:1,%c:1,%c:1,%c:1,%c:1}", 'a' + digitV[0], 'a' + digitV[1], 'a' + digitV[2], 'a' + digitV[3], 'a' + digitV[4]);
    COR_CHECK_STR(sorted(text), "{a:1,b:1,c:1,d:1,e:1}");
  }
}


COR_TEST(arrayElements)
{
  COR_CHECK_STR(arraySorted("[3,1,2]"), "[1,2,3]");
  COR_CHECK_STR(arraySorted("[c,1,2.5,1.5,a,true,false,null,[],{}]"), "[a,c,1,1.5,2.5,false,true,null,{},[]]");      // by type, then value
  COR_CHECK_STR(arraySorted("[[2,1,3],[1,2]]"), "[[1,2],[1,2,3]]");
  COR_CHECK_STR(arraySorted("[{b:2,a:1},{a:1},{a:0,c:[2,1]}]"), "[{a:0,c:[1,2]},{a:1},{a:1,b:2}]");
  COR_CHECK_STR(arraySorted("[]"), "[]");
  COR_CHECK_STR(arraySorted("{b:1,a:2}"), "{b:1,a:2}");                 // not an array: untouched
}


COR_TEST(nodeCompare)
{
  CorNode none = { .type = CorNone };
  CorNode odd  = { .type = (CorValueType) 77 };

  COR_CHECK_INT(corTreeNodeCompare(testTree("{a:1}"), testTree("{a:1}")), 0);
  COR_CHECK(corTreeNodeCompare(testTree("{a:1}"), testTree("{b:1}")) < 0);
  COR_CHECK(corTreeNodeCompare(testTree("2.5"), testTree("1.5")) > 0);
  COR_CHECK(corTreeNodeCompare(testTree("1.5"), testTree("2.5")) < 0);
  COR_CHECK_INT(corTreeNodeCompare(testTree("1.5"), testTree("1.5")), 0);
  COR_CHECK(corTreeNodeCompare(corTreeString(testAllocP, NULL, NULL), testTree("a")) < 0);
  COR_CHECK_INT(corTreeNodeCompare(corTreeString(testAllocP, NULL, NULL), testTree("-")), 0);
  COR_CHECK_INT(corTreeNodeCompare(&none, &none), 0);
  COR_CHECK_INT(corTreeNodeCompare(&odd, &odd), 0);
}


COR_TEST(stringArray)
{
  CorNode* treeP = testTree("[c,a,d,b,a]");

  corTreeStringArraySort(treeP);
  COR_CHECK_STR(testText(treeP), "[a,a,b,c,d]");

  treeP = testTree("[]");
  corTreeStringArraySort(treeP);
  COR_CHECK_STR(testText(treeP), "[]");
}


COR_TEST(sortedInsert)
{
  const char* valueV[] = { "m", "c", "z", "p", "c", "a" };
  CorNode*    treeP    = testTree("[]");

  for (int ix = 0; ix < 6; ix++)
    corTreeStringArraySortedInsert(treeP, testTree(valueV[ix]));
  COR_CHECK_STR(testText(treeP), "[a,c,m,p,z]");
}


COR_TEST(duplicateMembers)
{
  CorNode* treeP = testTree("{a:1,b:{x:1,x:2},a:2,c:[{y:1,y:2,y:3}],b:3}");

  COR_CHECK_INT(corTreeDuplicateMembersRemove(treeP), 5);
  COR_CHECK_STR(testText(treeP), "{a:1,b:{x:1},c:[{y:1}]}");
  COR_CHECK_INT(corTreeDuplicateMembersRemove(treeP), 0);
  COR_CHECK_INT(corTreeDuplicateMembersRemove(testTree("5")), 0);
}
