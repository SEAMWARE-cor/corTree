//
// FILE            corTreeEqualTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corTree/corTreeEqual.h"

#include "testTree.h"                   // testTree


//
// equal - both ways round: it cannot depend on which is asked about which
//
static bool equal(const char* a, const char* b)
{
  bool ab = corTreeEqual(testTree(a), testTree(b));

  COR_CHECK_INT(corTreeEqual(testTree(b), testTree(a)), ab);
  return ab;
}


COR_TEST(scalars)
{
  COR_CHECK(equal("a", "a"));
  COR_CHECK(!equal("a", "b"));
  COR_CHECK(equal("1", "1"));
  COR_CHECK(!equal("1", "2"));
  COR_CHECK(equal("1.5", "1.5"));
  COR_CHECK(equal("1", "1.0"));
  COR_CHECK(!equal("1", "1.5"));
  COR_CHECK(equal("true", "true"));
  COR_CHECK(!equal("true", "false"));
  COR_CHECK(equal("null", "null"));
  COR_CHECK(!equal("null", "false"));
  COR_CHECK(!equal("1", "true"));
}


COR_TEST(noNode)
{
  COR_CHECK(corTreeEqual(NULL, NULL));
  COR_CHECK(!corTreeEqual(testTree("null"), NULL));
  COR_CHECK(!corTreeEqual(NULL, testTree("null")));
}


COR_TEST(noString)                                                      // corTreeString(kaP, name, NULL)
{
  CorNode* nothingP = corTreeString(testAllocP, NULL, NULL);

  COR_CHECK(corTreeEqual(nothingP, corTreeString(testAllocP, NULL, NULL)));
  COR_CHECK(!corTreeEqual(nothingP, testTree("a")));
  COR_CHECK(!corTreeEqual(testTree("a"), nothingP));
}


COR_TEST(unknownType)
{
  CorNode a = { .type = (CorValueType) 77 };

  COR_CHECK(!corTreeEqual(&a, &a));
}


COR_TEST(arrays)
{
  COR_CHECK(equal("[]", "[]"));
  COR_CHECK(equal("[1,[a],{b:2}]", "[1,[a],{b:2}]"));
  COR_CHECK(!equal("[1,2]", "[2,1]"));
  COR_CHECK(!equal("[1,2]", "[1]"));
  COR_CHECK(!equal("[]", "{}"));
}


COR_TEST(objects)
{
  COR_CHECK(equal("{}", "{}"));
  COR_CHECK(equal("{a:1,b:{c:2,d:3}}", "{b:{d:3,c:2},a:1}"));           // unordered
  COR_CHECK(!equal("{a:1}", "{b:1}"));
  COR_CHECK(!equal("{a:1}", "{a:2}"));
  COR_CHECK(!equal("{a:1}", "{a:1,b:2}"));
}


COR_TEST(repeatedMember)
{
  COR_CHECK(!equal("{a:1,a:1}", "{a:1,b:2}"));
  COR_CHECK(equal("{a:1,a:1}", "{a:1,a:1}"));
  COR_CHECK(equal("{a:1,a:2}", "{a:1,a:3}"));                           // the first counts, as for a lookup
  COR_CHECK(equal("{a:1,a:2,b:3}", "{b:3,a:1}"));
  COR_CHECK(!equal("{a:1,a:2}", "{a:2,a:1}"));
  COR_CHECK(equal("{x:0,a:5,a:1}", "{a:5,a:1,x:0}"));
  COR_CHECK(!equal("{x:0,a:1}", "{a:5,a:1,x:0}"));
}
