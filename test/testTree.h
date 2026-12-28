#ifndef CORTREE_TEST_TESTTREE_H_
#define CORTREE_TEST_TESTTREE_H_

//
// FILE            testTree.h
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// What the tests of corTree build and compare with: a tree from a short text, and back
//
//   testTree("{b:1,a:[x,2.5,true,null],c:{}}")     names and strings without quotes; '-' is the empty string
//   testText(treeP)                                the same text, from a tree
//
#include <stdio.h>                      // snprintf
#include <stdlib.h>                     // strtod, strtoll
#include <string.h>                     // strchr, strcmp

#include "corAlloc/corAlloc.h"          // CorAlloc
#include "corTree/CorNode.h"            // CorNode
#include "corTree/corTreeBuilder.h"     // corTree*



static CorAlloc  testArena;
static CorAlloc* testAllocP = &testArena;   // where testTree takes its nodes; NULL - the tree heap (the test frees them)

static __attribute__((constructor)) void testArenaInit(void)
{
  static char buf[4096];

  corAllocBufferInit(&testArena, buf, sizeof(buf), 16 * 1024, NULL, "test trees");
}

static inline int testToken(const char** pP, char* buf, int size, const char* ends)
{
  int len = 0;

  while ((**pP != 0) && (strchr(ends, **pP) == NULL) && (len < size - 1))
    buf[len++] = *(*pP)++;
  buf[len] = 0;

  return len;
}

static inline CorNode* testNode(const char** pP, const char* name)
{
  if ((**pP == '{') || (**pP == '['))
  {
    bool     object     = (**pP == '{');
    char     endChar    = object ? '}' : ']';
    CorNode* containerP = object ? corTreeObject(testAllocP, name) : corTreeArray(testAllocP, name);

    ++*pP;
    while (**pP != endChar)
    {
      char member[64];

      if (object)
      {
        testToken(pP, member, sizeof(member), ":");
        ++*pP;
      }
      corTreeChildAdd(containerP, testNode(pP, object ? member : NULL));
      if (**pP == ',')
        ++*pP;
    }
    ++*pP;

    return containerP;
  }

  char  value[256];
  char* endP;

  testToken(pP, value, sizeof(value), ",}]");

  if (strcmp(value, "true")  == 0)  return corTreeBoolean(testAllocP, name, true);
  if (strcmp(value, "false") == 0)  return corTreeBoolean(testAllocP, name, false);
  if (strcmp(value, "null")  == 0)  return corTreeNull(testAllocP, name);
  if (strcmp(value, "-")     == 0)  return corTreeString(testAllocP, name, "");

  long long i = strtoll(value, &endP, 10);
  if (*endP == 0)
    return corTreeInteger(testAllocP, name, i);

  double f = strtod(value, &endP);
  if (*endP == 0)
    return corTreeFloat(testAllocP, name, f);

  return corTreeString(testAllocP, name, value);
}

static inline CorNode* testTree(const char* text)
{
  return testNode(&text, NULL);
}

static inline int testRender(CorNode* nodeP, char* buf, int size)
{
  int len = 0;

  switch (nodeP->type)
  {
  case CorString:   return snprintf(buf, size, "%s", (nodeP->value.s == NULL) ? "(null)" : (nodeP->value.s[0] == 0) ? "-" : nodeP->value.s);
  case CorInt:      return snprintf(buf, size, "%lld", nodeP->value.i);
  case CorFloat:    return snprintf(buf, size, "%.17g", nodeP->value.f);
  case CorBoolean:  return snprintf(buf, size, "%s", nodeP->value.b ? "true" : "false");
  case CorNull:     return snprintf(buf, size, "null");
  case CorNone:     return snprintf(buf, size, "none");
  default:          break;
  }

  CorNode* lastP = NULL;

  buf[len++] = (nodeP->type == CorObject) ? '{' : '[';
  for (CorNode* childP = nodeP->value.head; childP != NULL; childP = childP->next)
  {
    if (childP != nodeP->value.head)
      buf[len++] = ',';
    if (nodeP->type == CorObject)
      len += snprintf(&buf[len], size - len, "%s:", childP->name);
    len  += testRender(childP, &buf[len], size - len);
    lastP = childP;
  }
  buf[len++] = (nodeP->type == CorObject) ? '}' : ']';
  if ((nodeP->value.head != NULL) && (nodeP->value.tail != lastP))       // every edit must leave the tail right
    len += snprintf(&buf[len], size - len, "!tail");
  buf[len] = 0;

  return len;
}

static inline const char* testText(CorNode* nodeP)
{
  static char buf[8192];

  testRender(nodeP, buf, sizeof(buf));
  return buf;
}

static inline CorNode* testChild(CorNode* containerP, int ix)
{
  CorNode* childP = containerP->value.head;

  while (ix-- > 0)
    childP = childP->next;
  return childP;
}

#endif  // CORTREE_TEST_TESTTREE_H_
