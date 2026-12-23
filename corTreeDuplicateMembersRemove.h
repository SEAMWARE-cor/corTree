#ifndef CORTREE_DUPLICATE_MEMBERS_REMOVE_H_
#define CORTREE_DUPLICATE_MEMBERS_REMOVE_H_

//
// FILE            corTreeDuplicateMembersRemove.h
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
//
// SPDX-License-Identifier: Apache-2.0
//
#include "corTree/CorNode.h"         // CorNode



// -----------------------------------------------------------------------------
//
// corTreeDuplicateMembersRemove - a member repeated in an object: the first one kept, the later ones removed
//
// Every object in the tree, nested ones and those inside arrays included. Returns the number of members removed.
//
extern int corTreeDuplicateMembersRemove(CorNode* nodeP);

#endif  // CORTREE_DUPLICATE_MEMBERS_REMOVE_H_
