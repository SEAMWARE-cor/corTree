#ifndef CORTREE_TEST_MOCKS_H_
#define CORTREE_TEST_MOCKS_H_

//
// FILE            mocks.h
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The system's functions that a test can replace - see COR_MOCK in corBase/corUnitTest.h. One line each: the makefile reads them.
//
#include <pthread.h>                    // pthread_key_t
#include <stddef.h>                     // size_t
#include <sys/types.h>                  // off_t

#include "corBase/corUnitTest.h"        // COR_MOCK

COR_MOCK(void*, malloc, (size_t size), (size))
COR_MOCK(void*, calloc, (size_t n, size_t size), (n, size))
COR_MOCK(void*, realloc, (void* p, size_t size), (p, size))
COR_MOCK(void*, mmap, (void* p, size_t size, int prot, int flags, int fd, off_t offset), (p, size, prot, flags, fd, offset))
COR_MOCK(int, pthread_key_create, (pthread_key_t* keyP, void (*fn)(void*)), (keyP, fn))

#endif  // CORTREE_TEST_MOCKS_H_
