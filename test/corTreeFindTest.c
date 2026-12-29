//
// FILE            corTreeFindTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corTree/corTreeLookup.h"
#include "corTree/corTreeNavigate.h"
#include "corTree/corTreeStringSiblingFind.h"
#include "corTree/corTreeStringValueLookupInArray.h"

#include "testTree.h"                   // testTree, testChild


COR_TEST(lookup)
{
  CorNode* treeP = testTree("{a:1,ab:2,a:3}");

  COR_CHECK(corTreeLookup(treeP, "a") == testChild(treeP, 0));          // the first of a name
  COR_CHECK(corTreeLookup(treeP, "ab") == testChild(treeP, 1));
  COR_CHECK(corTreeLookup(treeP, "b") == NULL);
  COR_CHECK(corTreeLookup(treeP, NULL) == NULL);
  COR_CHECK(corTreeLookup(testTree("[a]"), "a") == NULL);

  COR_CHECK(corTreeLookupWithStrcmp(treeP, (char*) "ab") == testChild(treeP, 1));
  COR_CHECK(corTreeLookupWithStrcmp(treeP, (char*) "b") == NULL);
  COR_CHECK(corTreeLookupWithStrcmp(treeP, NULL) == NULL);
  COR_CHECK(corTreeLookupWithStrcmp(testTree("[a]"), (char*) "a") == NULL);
}


COR_TEST(navigate)
{
  CorNode*    treeP      = testTree("{a:{b:{c:1}},d:2}");
  CorNode*    parentP    = NULL;
  bool        lastOnly   = false;
  const char* abc[]      = { "a", "b", "c", NULL };
  const char* abx[]      = { "a", "b", "x", NULL };
  const char* axc[]      = { "a", "x", "c", NULL };
  const char* intoInt[]  = { "d", "e", NULL };

  CorNode* cP = corTreeNavigate(treeP, abc, &parentP, &lastOnly);
  if (COR_CHECK(cP != NULL))
    COR_CHECK_INT(cP->value.i, 1);
  COR_CHECK_STR(parentP->name, "b");

  COR_CHECK(corTreeNavigate(treeP, abx, &parentP, &lastOnly) == NULL);
  COR_CHECK((lastOnly == true) && (strcmp(parentP->name, "b") == 0));
  COR_CHECK(corTreeNavigate(treeP, axc, &parentP, &lastOnly) == NULL);
  COR_CHECK((lastOnly == false) && (strcmp(parentP->name, "a") == 0));
  COR_CHECK(corTreeNavigate(treeP, intoInt, NULL, NULL) == NULL);

  COR_CHECK(corTreeNavigate2(treeP, (char**) abc) == cP);
  COR_CHECK(corTreeNavigate2(treeP, (char**) axc) == NULL);
}


COR_TEST(strings)
{
  CorNode* arrayP = testTree("[1,x,y,x]");

  COR_CHECK(corTreeStringSiblingFind(arrayP->value.head, "x") == testChild(arrayP, 1));
  COR_CHECK(corTreeStringSiblingFind(testChild(arrayP, 2), "x") == testChild(arrayP, 3));
  COR_CHECK(corTreeStringSiblingFind(arrayP->value.head, "z") == NULL);

  COR_CHECK(corTreeStringValueLookupInArray(arrayP, "y") == testChild(arrayP, 2));
  COR_CHECK(corTreeStringValueLookupInArray(arrayP, "z") == NULL);
  COR_CHECK(corTreeStringValueLookupInArray(testTree("y"), "y") == NULL);
  COR_CHECK(corTreeStringValueLookupInArray(NULL, "y") == NULL);
}
