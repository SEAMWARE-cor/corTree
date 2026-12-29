//
// FILE            CorNodeTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corTree/CorNode.h"

#include "testTree.h"                   // testTree


COR_TEST(typeNames)
{
  const char* nameV[] = { "None", "String", "Int", "Float", "Bool", "Null", "Object", "Array" };

  for (int type = CorNone; type <= CorArray; type++)
    COR_CHECK_STR(corTreeValueType((CorValueType) type), nameV[type]);
  COR_CHECK_STR(corTreeValueType((CorValueType) 77), "Unknown");
}


COR_TEST(values)
{
  char    buf[32];
  CorNode node;

  COR_CHECK_STR(corTreeValue(testTree("abc"), buf, sizeof(buf)), "abc");
  COR_CHECK_STR(corTreeValue(testTree("-12"), buf, sizeof(buf)), "-12");
  COR_CHECK_STR(corTreeValue(testTree("2.5"), buf, sizeof(buf)), "2.500000");
  COR_CHECK_STR(corTreeValue(testTree("null"), buf, sizeof(buf)), "Null");
  COR_CHECK_STR(corTreeValue(testTree("{}"), buf, sizeof(buf)), "Object");
  COR_CHECK_STR(corTreeValue(testTree("[]"), buf, sizeof(buf)), "Array");
  COR_CHECK(strcmp(corTreeValue(testTree("true"), buf, sizeof(buf)), corTreeValue(testTree("false"), buf, sizeof(buf))) != 0);
  COR_CHECK_STR(corTreeValue(testTree("123456789"), buf, 4), "123");     // cut to the buffer

  node.type = CorNone;
  COR_CHECK_STR(corTreeValue(&node, buf, sizeof(buf)), "None");
  node.type = (CorValueType) 77;
  COR_CHECK_STR(corTreeValue(&node, buf, sizeof(buf)), "unknown value");
}


COR_TEST(layout)
{
  COR_CHECK_INT(corNodeLayout, 2);
  COR_CHECK_INT(corNodeLayout2, 2);
}
