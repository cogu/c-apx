/*****************************************************************************
 * \file      apx_es_autosar_os_template.h
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Reference AUTOSAR OS / Tier-1 BSP integration template for APX-ES
 *
 * Copy this header into your ECU integration layer and select either Option 1
 * (ISR-safe interrupt disable / Tier-1 BSP critical section) or Option 2
 * (task-level preemption lock via AUTOSAR OS Resource or SchM ExclusiveArea).
 *
 * Rules for RTOS / AUTOSAR OS integration:
 *   1. ApxNode_Write_* / ApxNode_Read_* may be called from application tasks
 *      (and ISRs ONLY when Option 1 is selected).
 *   2. apx_es_client_on_open(), apx_es_client_on_close(),
 *      apx_es_client_on_message() / on_rx_bytes(), and apx_es_client_run()
 *      MUST all run in the same dedicated APX communication task (e.g. a
 *      cyclic ApxEs_MainFunction() runnable).
 *   3. Callbacks registered in apx_static_node_handlers_t (e.g. *_Cbk()) are
 *      ALWAYS invoked outside the critical-section lock by apx_es_node_t.
 *   4. Two-phase startup: call ApxEs_Init() (create client + bind storage +
 *      ApxNode_Attach_*) during EcuM_StartupTwo BEFORE the OS scheduler starts
 *      so SWCs can safely call ApxNode_Read_* / ApxNode_Write_* immediately;
 *      call apx_es_client_on_open() once the IPC / SPI / UART link comes up.
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_AUTOSAR_OS_TEMPLATE_H
#define APX_ES_AUTOSAR_OS_TEMPLATE_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es/platform.h"

/*
 * Select ONE critical-section strategy in your ECU build flags:
 *   - APX_ES_AUTOSAR_LOCK_SUSPEND_ALL_INTERRUPTS (Option 1a - safest, ISR-safe)
 *   - APX_ES_AUTOSAR_LOCK_BSP_CRITICAL           (Option 1b - Tier-1 BSP lock)
 *   - APX_ES_AUTOSAR_LOCK_OS_RESOURCE            (Option 2a - task-level lock)
 *   - APX_ES_AUTOSAR_LOCK_SCHM_EXCLUSIVE_AREA    (Option 2b - BSW SchM lock)
 */

#if defined(APX_ES_AUTOSAR_LOCK_SUSPEND_ALL_INTERRUPTS)

/* Option 1a: Safest - disables Category 1 & Category 2 interrupts (nestable). */
# include "Os.h"

static void apx_es_autosar_lock(void *arg)
{
  (void)arg;
  SuspendAllInterrupts();
}

static void apx_es_autosar_unlock(void *arg)
{
  (void)arg;
  ResumeAllInterrupts();
}

#elif defined(APX_ES_AUTOSAR_LOCK_BSP_CRITICAL)

/* Option 1b: Tier-1 Board Support Package (BSP) critical section.
 * Replace Bsp_EnterCritical / Bsp_ExitCritical with your supplier BSP API. */
# include "Bsp_CriticalSection.h"

static void apx_es_autosar_lock(void *arg)
{
  (void)arg;
  Bsp_EnterCritical();
}

static void apx_es_autosar_unlock(void *arg)
{
  (void)arg;
  Bsp_ExitCritical();
}

#elif defined(APX_ES_AUTOSAR_LOCK_OS_RESOURCE)

/* Option 2a: Task-level preemption lock via AUTOSAR OS Resource.
 * Keeps Category 1/2 interrupts running (lower IRQ latency), but ISRs MUST NOT
 * call ApxNode_Write_* / ApxNode_Read_* or touch the APX command queue. */
# include "Os.h"

# ifndef APX_ES_OS_RESOURCE
#  define APX_ES_OS_RESOURCE RES_SCHEDULER
# endif

static void apx_es_autosar_lock(void *arg)
{
  (void)arg;
  (void)GetResource(APX_ES_OS_RESOURCE);
}

static void apx_es_autosar_unlock(void *arg)
{
  (void)arg;
  (void)ReleaseResource(APX_ES_OS_RESOURCE);
}

#elif defined(APX_ES_AUTOSAR_LOCK_SCHM_EXCLUSIVE_AREA)

/* Option 2b: AUTOSAR BSW Schedule Manager (SchM) Exclusive Area. */
# include "SchM_ApxEs.h"

static void apx_es_autosar_lock(void *arg)
{
  (void)arg;
  SchM_Enter_ApxEs_APX_ES_EXCLUSIVE_AREA_0();
}

static void apx_es_autosar_unlock(void *arg)
{
  (void)arg;
  SchM_Exit_ApxEs_APX_ES_EXCLUSIVE_AREA_0();
}

#else

/* Fallback no-op stub for single-threaded or documentation builds. */
static void apx_es_autosar_lock(void *arg) { (void)arg; }
static void apx_es_autosar_unlock(void *arg) { (void)arg; }

#endif

/**
 * \brief Returns an apx_es_lock_t bound to the selected AUTOSAR OS / BSP lock.
 */
static apx_es_lock_t apx_es_autosar_os_lock(void)
{
  apx_es_lock_t lock;
  lock.arg = NULL;
  lock.lock = apx_es_autosar_lock;
  lock.unlock = apx_es_autosar_unlock;
  return lock;
}

#endif // APX_ES_AUTOSAR_OS_TEMPLATE_H
