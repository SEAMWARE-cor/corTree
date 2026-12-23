//
// FILE            corTreeDuplicateMembersRemove.c - a member repeated in an object: the first one kept
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
//
// SPDX-License-Identifier: Apache-2.0
//
#include <stddef.h>                          // NULL

#include "corBase/corStrEq.h"                // corStrEq

#include "corTree/CorNode.h"                 // CorNode
#include "corTree/corTreeDuplicateMembersRemove.h"  // Own interface



// -----------------------------------------------------------------------------
//
// corTreeDuplicateMembersRemove - a member repeated in an object: the first one kept, the later ones removed
//
// JSON allows a name twice in one object and leaves the meaning to the reader: a lookup (corTreeLookup) finds the
// first, a renderer writes both. Removed here, every reader sees the first.
//
// A removed member is unlinked, not freed: it belongs to the tree's allocator (with corTreeHeapAlloc, free it - and
// its children - by walking the tree before this call, or accept it stays until the heap goes).
//
int corTreeDuplicateMembersRemove(CorNode* nodeP)
{
  if ((nodeP->type != CorObject) && (nodeP->type != CorArray))
    return 0;

  int      removed = 0;
  CorNode* prevP   = NULL;
  CorNode* childP  = nodeP->value.head;

  while (childP != NULL)
  {
    CorNode* nextP     = childP->next;
    bool     duplicate = false;

    if (nodeP->type == CorObject)
    {
      for (CorNode* earlierP = nodeP->value.head; earlierP != childP; earlierP = earlierP->next)
      {
        if (corStrEq(earlierP->name, childP->name) == true)
        {
          duplicate = true;
          break;
        }
      }
    }

    if (duplicate == true)
    {
      prevP->next = nextP;                   // never the head: the first of a name is not a duplicate
      if (nodeP->value.tail == childP)
        nodeP->value.tail = prevP;
      ++removed;
    }
    else
    {
      removed += corTreeDuplicateMembersRemove(childP);
      prevP    = childP;
    }

    childP = nextP;
  }

  return removed;
}
