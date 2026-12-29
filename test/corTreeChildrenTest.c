//
// FILE            corTreeChildrenTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corTree/corTreeChildAddOrReplace.h"
#include "corTree/corTreeChildCount.h"
#include "corTree/corTreeChildMove.h"
#include "corTree/corTreeChildPrepend.h"
#include "corTree/corTreeChildReplace.h"
#include "corTree/corTreeNodeCopy.h"
#include "corTree/corTreeNodeDecouple.h"

#include "testTree.h"                   // testTree, testText


COR_TEST(count)
{
  COR_CHECK_INT(corTreeChildCount(testTree("[]")), 0);
  COR_CHECK_INT(corTreeChildCount(testTree("[a,[b,c],d]")), 3);
}


COR_TEST(prepend)
{
  CorNode* treeP = testTree("[]");

  corTreeChildPrepend(treeP, testTree("b"));
  COR_CHECK_STR(testText(treeP), "[b]");
  corTreeChildPrepend(treeP, testTree("a"));
  corTreeChildAdd(treeP, testTree("c"));
  COR_CHECK_STR(testText(treeP), "[a,b,c]");
}


COR_TEST(replace)
{
  CorNode* treeP = testTree("[a,b,c]");

  corTreeChildReplace(treeP, testChild(treeP, 0), testTree("x"));
  COR_CHECK_STR(testText(treeP), "[x,b,c]");
  corTreeChildReplace(treeP, testChild(treeP, 1), testTree("y"));
  corTreeChildReplace(treeP, testChild(treeP, 2), testTree("[]"));
  COR_CHECK_STR(testText(treeP), "[x,y,[]]");
  corTreeChildReplace(treeP, treeP, testTree("w"));                      // not a child of it
  COR_CHECK_STR(testText(treeP), "[x,y,[]]");
}


COR_TEST(addOrReplace)
{
  CorNode* treeP = testTree("{a:1,b:2}");
  CorNode* oldP  = testChild(treeP, 0);

  COR_CHECK(corTreeChildAddOrReplace(treeP, "a", corTreeString(testAllocP, "a", "new")) == oldP);
  COR_CHECK(oldP->next == NULL);
  COR_CHECK(corTreeChildAddOrReplace(treeP, "c", corTreeInteger(testAllocP, "c", 3)) == NULL);
  COR_CHECK_STR(testText(treeP), "{a:new,b:2,c:3}");
}


COR_TEST(move)
{
  CorNode* fromP  = testTree("[a,b]");
  CorNode* toP    = testTree("[x,y]");
  CorNode* otherP = testChild(toP, 0);

  corTreeChildMove(fromP, toP, testChild(fromP, 0));
  COR_CHECK_STR(testText(fromP), "[b]");
  COR_CHECK_STR(testText(toP), "[x,y,a]");

  corTreeChildMove(fromP, testTree("[]"), otherP);                      // not in fromP: stays where it is
  COR_CHECK_STR(testText(toP), "[x,y,a]");
}


COR_TEST(decouple)
{
  CorNode* treeP = testTree("[a,b,c]");

  corTreeNodeDecouple(treeP, testChild(treeP, 2), testChild(treeP, 1));
  COR_CHECK_STR(testText(treeP), "[a,b]");
  corTreeNodeDecouple(treeP, testChild(treeP, 0), NULL);
  COR_CHECK_STR(testText(treeP), "[b]");
  corTreeNodeDecouple(treeP, testChild(treeP, 0), NULL);
  COR_CHECK((treeP->value.head == NULL) && (treeP->value.tail == NULL));
}


COR_TEST(nodeCopy)
{
  CorNode  to;
  CorNode* arrayP = testTree("[a,b]");

  corTreeNodeCopy(&to, arrayP);
  COR_CHECK_STR(testText(&to), "[a,b]");

  to.value.tail = arrayP;
  corTreeNodeCopy(&to, testTree("7"));
  COR_CHECK_STR(testText(&to), "7");
  COR_CHECK(to.value.tail == arrayP);                                   // a scalar has no tail to copy
}
