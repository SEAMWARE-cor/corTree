#ifndef CORTREE_EQUAL_H_
#define CORTREE_EQUAL_H_

//
// FILE            corTreeEqual.h
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
//
// SPDX-License-Identifier: Apache-2.0
//
#include <stdbool.h>                       // bool

#include "corTree/CorNode.h"               // CorNode



// -----------------------------------------------------------------------------
//
// corTreeEqual - are two nodes the same JSON value?
//
extern bool corTreeEqual(CorNode* aP, CorNode* bP);

#endif  // CORTREE_EQUAL_H_
