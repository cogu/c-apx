/*****************************************************************************
 * \file      apx_es_host_platform.h
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     POSIX pthread mutex critical-section port for APX-ES host testing
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_HOST_PLATFORM_H
#define APX_ES_HOST_PLATFORM_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es/platform.h"
#include <pthread.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

/** POSIX mutex-backed critical section for host simulation and integration tests. */
typedef struct apx_es_posix_lock_tag
{
  pthread_mutex_t mutex; /**< Underlying POSIX mutex. */
} apx_es_posix_lock_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Initializes a POSIX mutex lock wrapper.
 * \return 0 on success, non-zero errno on failure.
 */
int apx_es_posix_lock_init(apx_es_posix_lock_t *self);

/**
 * \brief Destroys a POSIX mutex lock wrapper.
 */
void apx_es_posix_lock_destroy(apx_es_posix_lock_t *self);

/**
 * \brief Returns an apx_es_lock_t vtable bound to \p self.
 */
apx_es_lock_t apx_es_posix_lock_interface(apx_es_posix_lock_t *self);

#ifdef __cplusplus
}
#endif

#endif // APX_ES_HOST_PLATFORM_H
