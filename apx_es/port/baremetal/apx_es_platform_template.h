/*****************************************************************************
 * \file      apx_es_platform_template.h
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Reference bare-metal ARM Cortex-M critical-section template
 *
 * Copy into your bare-metal firmware project (e.g. Arduino Zero / Cortex-M0+
 * or Arduino Due / Cortex-M3) to protect apx_es port buffers and command
 * queues against ISR preemption using nestable PRIMASK save/restore.
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_PLATFORM_TEMPLATE_H
#define APX_ES_PLATFORM_TEMPLATE_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es/platform.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Nestable PRIMASK interrupt-lock state for bare-metal ARM Cortex-M.
 */
typedef struct apx_es_cortexm_lock_state_tag
{
  uint32_t saved_primask; /**< Captured PRIMASK register value on outer lock entry. */
  uint32_t nesting;       /**< Current critical-section nesting depth. */
} apx_es_cortexm_lock_state_t;

//////////////////////////////////////////////////////////////////////////////
// INLINE IMPLEMENTATION
//////////////////////////////////////////////////////////////////////////////

#if defined(__ARM_ARCH) && (defined(__GNUC__) || defined(__clang__))

static uint32_t apx_es_cortexm_read_primask(void)
{
  uint32_t primask;
  __asm__ volatile("mrs %0, primask" : "=r"(primask)::"memory");
  return primask;
}

static void apx_es_cortexm_write_primask(uint32_t primask)
{
  __asm__ volatile("msr primask, %0" ::"r"(primask) : "memory");
}

static void apx_es_cortexm_disable_irq(void) { __asm__ volatile("cpsid i" ::: "memory"); }

static void apx_es_cortexm_lock_acquire(void *arg)
{
  apx_es_cortexm_lock_state_t *st = (apx_es_cortexm_lock_state_t *)arg;
  uint32_t const prev = apx_es_cortexm_read_primask();
  apx_es_cortexm_disable_irq();
  if (st->nesting == 0u)
  {
    st->saved_primask = prev;
  }
  st->nesting++;
}

static void apx_es_cortexm_lock_release(void *arg)
{
  apx_es_cortexm_lock_state_t *st = (apx_es_cortexm_lock_state_t *)arg;
  if (st->nesting > 0u)
  {
    st->nesting--;
    if (st->nesting == 0u)
    {
      apx_es_cortexm_write_primask(st->saved_primask);
    }
  }
}

#else

/* Non-ARM fallback stub so this template can be syntax-checked on host builds. */
static void apx_es_cortexm_lock_acquire(void *arg)
{
  apx_es_cortexm_lock_state_t *st = (apx_es_cortexm_lock_state_t *)arg;
  st->nesting++;
}

static void apx_es_cortexm_lock_release(void *arg)
{
  apx_es_cortexm_lock_state_t *st = (apx_es_cortexm_lock_state_t *)arg;
  if (st->nesting > 0u)
  {
    st->nesting--;
  }
}

#endif

/**
 * \brief Initializes \p state and returns an apx_es_lock_t for Cortex-M.
 */
static apx_es_lock_t apx_es_cortexm_lock_init(apx_es_cortexm_lock_state_t *state)
{
  apx_es_lock_t lock;
  state->saved_primask = 0u;
  state->nesting = 0u;
  lock.arg = state;
  lock.lock = apx_es_cortexm_lock_acquire;
  lock.unlock = apx_es_cortexm_lock_release;
  return lock;
}

#ifdef __cplusplus
}
#endif

#endif // APX_ES_PLATFORM_TEMPLATE_H
