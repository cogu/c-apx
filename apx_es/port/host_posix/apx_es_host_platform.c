/*****************************************************************************
 * \file      apx_es_host_platform.c
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     POSIX pthread mutex critical-section port for APX-ES host testing
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es_host_platform.h"
#include <stddef.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void posix_lock_acquire(void *arg)
{
  apx_es_posix_lock_t *self = (apx_es_posix_lock_t *)arg;
  if (self != NULL)
  {
    (void)pthread_mutex_lock(&self->mutex);
  }
}

static void posix_lock_release(void *arg)
{
  apx_es_posix_lock_t *self = (apx_es_posix_lock_t *)arg;
  if (self != NULL)
  {
    (void)pthread_mutex_unlock(&self->mutex);
  }
}

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

int apx_es_posix_lock_init(apx_es_posix_lock_t *self)
{
  if (self == NULL)
  {
    return -1;
  }
  return pthread_mutex_init(&self->mutex, NULL);
}

void apx_es_posix_lock_destroy(apx_es_posix_lock_t *self)
{
  if (self != NULL)
  {
    (void)pthread_mutex_destroy(&self->mutex);
  }
}

apx_es_lock_t apx_es_posix_lock_interface(apx_es_posix_lock_t *self)
{
  apx_es_lock_t lock;
  lock.arg = self;
  lock.lock = posix_lock_acquire;
  lock.unlock = posix_lock_release;
  return lock;
}
