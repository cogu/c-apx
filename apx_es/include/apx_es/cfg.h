/*****************************************************************************
 * \file      cfg.h
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     APX-ES compile-time configuration defaults
 *
 * Copyright (c) 2026-2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_CFG_H
#define APX_ES_CFG_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#ifdef APX_ES_USER_CFG_H
# include APX_ES_USER_CFG_H
#endif

#include "apx/remotefile.h"

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

/** Maximum number of static APX nodes attached to a single apx_es_client_t. */
#ifndef APX_ES_MAX_NODES
# define APX_ES_MAX_NODES 4u
#endif

/** Maximum number of virtual files per local or remote file map. */
#ifndef APX_ES_MAX_FILES
# define APX_ES_MAX_FILES 16u
#endif

/** Maximum number of concurrently requested remote files per file manager. */
#ifndef APX_ES_MAX_REQUESTED_FILES
# define APX_ES_MAX_REQUESTED_FILES 16u
#endif

/** Maximum virtual file name length in bytes (excluding null terminator). */
#ifndef APX_ES_MAX_FILE_NAME_LEN
# define APX_ES_MAX_FILE_NAME_LEN 63u
#endif

/**
 * Maximum internal buffer size used to stage an encoded RMFP command prior to
 * transmission or fragmentation. Defaults to fit the largest RMFP 1.1 command
 * (PUBLISH_SIGNED_COMPRESSED_FILE header + max file name + NUL).
 */
#ifndef APX_ES_MAX_CMD_BUF_SIZE
# define APX_ES_MAX_CMD_BUF_SIZE (RMF_PUBLISH_SIGNED_COMPRESSED_FILE_HEADER_SIZE + APX_ES_MAX_FILE_NAME_LEN + 1u)
#endif

/**
 * Optional upper bound on payload bytes per transmitted RMFP fragment.
 * Set to 0 to fragment only when limited by tx_buf_size or transport send_avail().
 */
#ifndef APX_ES_FRAGMENT_THRESHOLD
# define APX_ES_FRAGMENT_THRESHOLD 0u
#endif

#endif // APX_ES_CFG_H
