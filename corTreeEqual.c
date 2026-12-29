//
// FILE            corTreeEqual.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
//
// SPDX-License-Identifier: Apache-2.0
//
#include <stdbool.h>                       // bool
#include <stddef.h>                        // NULL
#include <string.h>                        // strcmp

#include "corBase/corStrEq.h"              // corStrEq

#include "corTree/CorNode.h"               // CorNode
#include "corTree/corTreeLookup.h"         // corTreeLookup
#include "corTree/corTreeEqual.h"          // Own interface



// -----------------------------------------------------------------------------
//
// corTreeEqual - are two nodes the same JSON value?
//
// The node names are not compared (an array item has none), only the values: as JSON compares them. The members of
// an object are compared by name, in any order (an object is unordered), the first of a repeated name; the items of an
// array in order.
// An Int and a Float are both a JSON number: 1 and 1.0 are equal.
//
bool corTreeEqual(CorNode* aP, CorNode* bP)
{
  if ((aP == NULL) || (bP == NULL))
    return aP == bP;

  if ((aP->type == CorInt) && (bP->type == CorFloat))  return (double) aP->value.i == bP->value.f;
  if ((aP->type == CorFloat) && (bP->type == CorInt))  return aP->value.f == (double) bP->value.i;

  if (aP->type != bP->type)
    return false;

  switch (aP->type)
  {
  case CorString:
    if ((aP->value.s == NULL) || (bP->value.s == NULL))       // corTreeString(kaP, name, NULL)
      return aP->value.s == bP->value.s;
    return strcmp(aP->value.s, bP->value.s) == 0;

  case CorInt:      return aP->value.i == bP->value.i;
  case CorFloat:    return aP->value.f == bP->value.f;
  case CorBoolean:  return aP->value.b == bP->value.b;
  case CorNull:
  case CorNone:     return true;

  case CorArray:
  {
    CorNode* aItemP = aP->value.head;
    CorNode* bItemP = bP->value.head;

    while ((aItemP != NULL) && (bItemP != NULL))
    {
      if (corTreeEqual(aItemP, bItemP) == false)
        return false;

      aItemP = aItemP->next;
      bItemP = bItemP->next;
    }

    return (aItemP == NULL) && (bItemP == NULL);
  }

  case CorObject:
  {
    //
    // Nearly always the names are the same, in the same order: one walk of the two. Of a repeated name the first counts,
    // as for a lookup
    //
    CorNode* aMemberP = aP->value.head;
    CorNode* bMemberP = bP->value.head;

    while ((aMemberP != NULL) && (bMemberP != NULL) && (corStrEq(aMemberP->name, bMemberP->name) == true))
    {
      if ((corTreeEqual(aMemberP, bMemberP) == false) && (corTreeLookup(aP, aMemberP->name) == aMemberP))
        return false;

      aMemberP = aMemberP->next;
      bMemberP = bMemberP->next;
    }

    //
    // From where they differ: the rest of a's members in b, with the same value - and the rest of b's names in a
    //
    for (; aMemberP != NULL; aMemberP = aMemberP->next)
    {
      CorNode* otherP = corTreeLookup(bP, aMemberP->name);

      if (((otherP == NULL) || (corTreeEqual(aMemberP, otherP) == false)) && (corTreeLookup(aP, aMemberP->name) == aMemberP))
        return false;
    }

    for (; bMemberP != NULL; bMemberP = bMemberP->next)
    {
      if (corTreeLookup(aP, bMemberP->name) == NULL)
        return false;
    }

    return true;
  }
  }

  return false;
}
