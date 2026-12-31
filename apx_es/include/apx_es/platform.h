/*****************************************************************************
 * \file      platform.h
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     APX-ES critical-section locking contract
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_PLATFORM_H
#define APX_ES_PLATFORM_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Critical-section lock or unlock callback signature.
 *
 * \param arg Opaque user context pointer from apx_es_lock_t. Integrators using
 *            global RTOS or interrupt-disable critical sections may ignore this.
 */
typedef void (*apx_es_lock_fn)(void *arg);

/**
 * \brief Pluggable critical-section lock descriptor.
 *
 * Either both \ref lock and \ref unlock are NULL (single-threaded / bare-metal
 * polling) or both are non-NULL.
 */
typedef struct apx_es_lock_tag
{
  apx_es_lock_fn lock;   /**< Enter critical section (may be NULL). */
  apx_es_lock_fn unlock; /**< Exit critical section (may be NULL). */
  void *arg;             /**< Opaque user context passed to lock/unlock. */
} apx_es_lock_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC INLINE HELPERS
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Acquires a critical section if configured.
 *
 * \param lock Lock descriptor (may be NULL).
 */
static inline void apx_es_lock_acquire(apx_es_lock_t const *lock)
{
  if ((lock != NULL) && (lock->lock != NULL))
  {
    lock->lock(lock->arg);
  }
}

/**
 * \brief Releases a critical section if configured.
 *
 * \param lock Lock descriptor (may be NULL).
 */
static inline void apx_es_lock_release(apx_es_lock_t const *lock)
{
  if ((lock != NULL) && (lock->unlock != NULL))
  {
    lock->unlock(lock->arg);
  }
}

#ifdef __cplusplus
}
#endif

#endif // APX_ES_PLATFORM_H
