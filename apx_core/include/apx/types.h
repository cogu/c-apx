/*****************************************************************************
 * \file      types.h
 * \author    Conny Gustafsson
 * \date      2017-02-20
 * \brief     Shared data types and definitions
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_TYPES_H
#define APX_TYPES_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/cfg.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif


//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
struct adt_str_tag;

/** Generic void-pointer callback or destructor function type. */
typedef void(apx_void_ptr_func_t)(void *arg);
/** Generic string-conversion callback returning a newly allocated adt_str_t. */
typedef struct adt_str_tag *(apx_to_string_func_t)(void *arg);
/** Callback invoked for non-fatal configuration warnings. */
typedef void (*apx_config_warning_cb)(void *arg, const char *warning);

/** Signed byte offset within a virtual file or port data buffer. */
typedef int32_t apx_offset_t;
/** Unsigned byte size for virtual files, buffers, and port counts. */
typedef uint32_t apx_size_t;
/** Zero-based port index within a node's provide or require port table. */
typedef APX_PORT_ID_TYPE apx_port_id_t;
/** Port identifier encoding direction in the MSB (0 = require port, 1 = provide port). */
typedef uint32_t apx_unique_port_id_t;
/** Zero-based data type index within an APX node definition. */
typedef uint32_t apx_type_id_t;
/** Zero-based computation list index within an APX node instance. */
typedef uint32_t apx_computation_list_id_t;
/** Zero-based data element index within an APX node instance. */
typedef uint32_t apx_element_id_t;
/** Server-assigned unique identifier for an active client connection. */
typedef uint32_t apx_connection_id_t;

/** Maximum type-reference chain depth allowed while resolving APX type aliases. */
#define MAX_TYPE_REF_FOLLOW_COUNT 255u

/** Sentinel value representing an invalid or absent port ID. */
#define APX_INVALID_PORT_ID ((apx_port_id_t)0xFFFFFFFFu)
/** Sentinel value representing an invalid or absent type ID. */
#define APX_INVALID_TYPE_ID ((apx_type_id_t)0xFFFFFFFFu)
/** Sentinel value representing an invalid or absent computation list ID. */
#define APX_INVALID_COMPUTATION_LIST_ID ((apx_computation_list_id_t)0xFFFFFFFFu)
/** Sentinel value representing an invalid or absent data element ID. */
#define APX_INVALID_ELEMENT_ID ((apx_element_id_t)0xFFFFFFFFu)

/** Bitmask isolating the 31-bit RemoteFile address field. */
#define APX_ADDRESS_MASK_INTERNAL ((uint32_t)0x7FFFFFFF)
/** Sentinel RemoteFile address indicating an unassigned or invalid address. */
#define APX_INVALID_ADDRESS ((uint32_t)0x7FFFFFFF)

/** Unsigned peer connection counter stored per port in APX IDL v1.3 .cin and .cout files. */
typedef APX_PORT_COUNT_TYPE apx_port_count_t;

/** Identifier for internal APX event-loop messages. */
typedef uint16_t apx_event_id_t;

/**
 * Byte-range write descriptor identifying a modified region inside a virtual file buffer.
 */
typedef struct apx_data_write_cmd_tag
{
  apx_offset_t offset; /**< Starting byte offset of the write. */
  apx_size_t len;      /**< Number of bytes written starting at offset. */
} apx_data_write_cmd_t;

/** Size in bytes of apx_data_write_cmd_t. */
#define APX_DATA_WRITE_CMD_SIZE sizeof(apx_data_write_cmd_t)

/** Classification of a server client connection. */
typedef uint8_t apx_connection_type_t;
#define APX_CONNECTION_TYPE_DEFAULT 0 /**< Standard APX node client connection. */
#define APX_CONNECTION_TYPE_MONITOR 1 /**< Server monitoring/diagnostic connection. */

/** Virtual file category recognized by APX node and file managers. */
typedef uint8_t apx_file_type_t;
#define APX_UNKNOWN_FILE_TYPE ((apx_file_type_t)0u)           /**< Unrecognized file extension. */
#define APX_DEFINITION_FILE_TYPE ((apx_file_type_t)1u)        /**< Node definition file (".apx"). */
#define APX_PROVIDE_PORT_DATA_FILE_TYPE ((apx_file_type_t)2u) /**< Provide-port data file (".out"). */
#define APX_REQUIRE_PORT_DATA_FILE_TYPE ((apx_file_type_t)3u) /**< Require-port data file (".in"). */
#define APX_PROVIDE_PORT_COUNT_FILE_TYPE ((apx_file_type_t)4u) /**< Provide-port connection count file (".cout"). */
#define APX_REQUIRE_PORT_COUNT_FILE_TYPE ((apx_file_type_t)5u) /**< Require-port connection count file (".cin"). */

/** First file type code reserved for user-defined virtual files (6-63 reserved for APX). */
#define APX_USER_DEFINED_FILE_TYPE_BEGIN ((apx_file_type_t)64u)

#define APX_PROVIDE_PORT_DATA_EXT ".out"   /**< Virtual file suffix for provide-port data. */
#define APX_REQUIRE_PORT_DATA_EXT ".in"    /**< Virtual file suffix for require-port data. */
#define APX_PROVIDE_PORT_COUNT_EXT ".cout" /**< Virtual file suffix for provide-port connection counts. */
#define APX_REQUIRE_PORT_COUNT_EXT ".cin"  /**< Virtual file suffix for require-port connection counts. */
#define APX_DEFINITION_FILE_EXT ".apx"     /**< Virtual file suffix for APX node definitions. */


/** Operating role of an APX runtime component (client, server, or monitor). */
typedef uint8_t apx_mode_t;
#define APX_NO_MODE ((apx_mode_t)0u)      /**< Uninitialized mode. */
#define APX_CLIENT_MODE ((apx_mode_t)1u)  /**< APX client runtime mode. */
#define APX_SERVER_MODE ((apx_mode_t)2u)  /**< APX server daemon mode. */
#define APX_MONITOR_MODE ((apx_mode_t)3u) /**< APX diagnostic monitor mode. */

/** Direction of an APX port (require vs. provide). */
typedef uint8_t apx_port_type_t;
#define APX_REQUIRE_PORT ((apx_port_type_t)0u) /**< Input port consuming data from a remote provider. */
#define APX_PROVIDE_PORT ((apx_port_type_t)1u) /**< Output port publishing data to subscribed consumers. */

/** MSB flag bit set in apx_unique_port_id_t for provide ports. */
#define APX_PORT_ID_PROVIDE_PORT 0x80000000
/** Bitmask stripping APX_PORT_ID_PROVIDE_PORT to recover the zero-based port ID. */
#define APX_PORT_ID_MASK 0x7FFFFFFF

/** Fundamental APX IDL data type code. */
typedef uint8_t apx_type_code_t;
#define APX_TYPE_CODE_NONE ((apx_type_code_t)0u)     /**< Unset or invalid type code. */
#define APX_TYPE_CODE_UINT8 ((apx_type_code_t)1u)    /**< Unsigned 8-bit integer ('C'). */
#define APX_TYPE_CODE_UINT16 ((apx_type_code_t)2u)   /**< Unsigned 16-bit integer ('S'). */
#define APX_TYPE_CODE_UINT32 ((apx_type_code_t)3u)   /**< Unsigned 32-bit integer ('L'). */
#define APX_TYPE_CODE_UINT64 ((apx_type_code_t)4u)   /**< Unsigned 64-bit integer ('Q'). */
#define APX_TYPE_CODE_INT8 ((apx_type_code_t)5u)     /**< Signed 8-bit integer ('c'). */
#define APX_TYPE_CODE_INT16 ((apx_type_code_t)6u)    /**< Signed 16-bit integer ('s'). */
#define APX_TYPE_CODE_INT32 ((apx_type_code_t)7u)    /**< Signed 32-bit integer ('l'). */
#define APX_TYPE_CODE_INT64 ((apx_type_code_t)8u)    /**< Signed 64-bit integer ('q'). */
#define APX_TYPE_CODE_CHAR ((apx_type_code_t)9u)     /**< Latin-1 character / string ('a'). */
#define APX_TYPE_CODE_CHAR8 ((apx_type_code_t)10u)   /**< UTF-8 character / string ('A'). */
#define APX_TYPE_CODE_CHAR16 ((apx_type_code_t)11u)  /**< UTF-16 character (reserved for APX IDL v1.4). */
#define APX_TYPE_CODE_CHAR32 ((apx_type_code_t)12u)  /**< UTF-32 character (reserved for APX IDL v1.4). */
#define APX_TYPE_CODE_BOOL ((apx_type_code_t)13u)    /**< Boolean value ('b'). */
#define APX_TYPE_CODE_BYTE ((apx_type_code_t)14u)    /**< Raw byte / byte array ('B'). */
#define APX_TYPE_CODE_RECORD ((apx_type_code_t)15u)  /**< Composite struct / record ("{}"). */
#define APX_TYPE_CODE_REF_ID ((apx_type_code_t)16u)  /**< Unresolved type reference by numeric ID (T[n]). */
#define APX_TYPE_CODE_REF_NAME ((apx_type_code_t)17u) /**< Unresolved type reference by name (T["Name"]). */
#define APX_TYPE_CODE_REF_PTR ((apx_type_code_t)18u) /**< Resolved pointer reference after node finalization. */

/** Lexer token classification for APX IDL declarations. */
typedef uint8_t apx_token_class_t;
#define APX_TOKEN_CLASS_NONE ((apx_token_class_t)0u)         /**< No token class. */
#define APX_TOKEN_CLASS_DATA_ELEMENT ((apx_token_class_t)1u) /**< Data element signature token. */
#define APX_TOKEN_GROUP_DECLARATION ((apx_token_class_t)2u)  /**< Group declaration (reserved for APX IDL v1.4). */
/** Function declaration (reserved for APX IDL v1.4). */
#define APX_TOKEN_FUNCTION_DECLARATION ((apx_token_class_t)3u)

#define UINT8_SIZE 1u  /**< Wire size of uint8_t in bytes. */
#define CHAR_SIZE 1u   /**< Wire size of a Latin-1 character in bytes. */
#define CHAR8_SIZE 1u  /**< Wire size of a UTF-8 code unit in bytes. */
#define BYTE_SIZE 1u   /**< Wire size of a raw byte element in bytes. */
#define BOOL_SIZE 1u   /**< Wire size of a boolean element in bytes. */
#define UINT16_SIZE 2u /**< Wire size of uint16_t in bytes. */
#define CHAR16_SIZE 2u /**< Wire size of a UTF-16 code unit in bytes. */
#define UINT32_SIZE 4u /**< Wire size of uint32_t in bytes. */
#define CHAR32_SIZE 4u /**< Wire size of a UTF-32 code unit in bytes. */
#define UINT64_SIZE 8u /**< Wire size of uint64_t in bytes. */
#define INT8_SIZE 1u   /**< Wire size of int8_t in bytes. */
#define INT16_SIZE 2u  /**< Wire size of int16_t in bytes. */
#define INT32_SIZE 4u  /**< Wire size of int32_t in bytes. */
#define INT64_SIZE 8u  /**< Wire size of int64_t in bytes. */

/** Length-prefix integer width used by dynamic arrays and dynamic strings. */
typedef uint8_t apx_size_type_t;
#define APX_SIZE_TYPE_NONE ((apx_size_type_t)0u)   /**< Fixed-length (no dynamic length prefix). */
#define APX_SIZE_TYPE_UINT8 ((apx_size_type_t)1u)  /**< 1-byte length prefix (max length <= 255). */
#define APX_SIZE_TYPE_UINT16 ((apx_size_type_t)2u) /**< 2-byte little-endian length prefix (max length <= 65535). */
#define APX_SIZE_TYPE_UINT32 ((apx_size_type_t)3u) /**< 4-byte little-endian length prefix (max length > 65535). */

#ifdef _MSC_VER
# define STRDUP _strdup /**< Portable string duplication macro (maps to _strdup on MSVC). */
#else
# define STRDUP strdup /**< Portable string duplication macro (maps to strdup on POSIX). */
#endif

#define APX_NODE_DEFAULT_VERSION_MAJOR 1 /**< Default APX IDL major version. */
#define APX_NODE_DEFAULT_VERSION_MINOR 3 /**< Default APX IDL minor version. */

/** Server and diagnostic logging severity level. */
typedef uint8_t apx_log_level_t;
#define APX_LOG_LEVEL_CRITICAL 0 /**< Critical failure (maps to syslog CRIT). */
#define APX_LOG_LEVEL_ERROR 1    /**< Runtime error (maps to syslog ERR). */
#define APX_LOG_LEVEL_WARNING 2  /**< Non-fatal warning (maps to syslog WARNING). */
#define APX_LOG_LEVEL_INFO 3     /**< Informational message (maps to syslog INFO). */
#define APX_LOG_LEVEL_DEBUG 4    /**< Verbose diagnostic trace (maps to syslog DEBUG). */
#define APX_MAX_LOG_LEVEL APX_LOG_LEVEL_DEBUG /**< Highest valid log severity level. */
#define APX_LOG_LEVEL_INVALID ((apx_log_level_t)255) /**< Sentinel invalid log level. */

/** Internal VM scalar register storage type. */
typedef uint8_t scalar_storage_type_t;
#define APX_VM_SCALAR_STORAGE_TYPE_NONE ((scalar_storage_type_t)0u)   /**< Uninitialized scalar storage. */
#define APX_VM_SCALAR_STORAGE_TYPE_INT32 ((scalar_storage_type_t)1u)  /**< Signed 32-bit storage. */
#define APX_VM_SCALAR_STORAGE_TYPE_UINT32 ((scalar_storage_type_t)2u) /**< Unsigned 32-bit storage. */
#define APX_VM_SCALAR_STORAGE_TYPE_INT64 ((scalar_storage_type_t)3u)  /**< Signed 64-bit storage. */
#define APX_VM_SCALAR_STORAGE_TYPE_UINT64 ((scalar_storage_type_t)4u) /**< Unsigned 64-bit storage. */
#define APX_VM_SCALAR_STORAGE_TYPE_BOOL ((scalar_storage_type_t)5u)   /**< Boolean storage. */
#define APX_VM_SCALAR_STORAGE_TYPE_CHAR ((scalar_storage_type_t)6u)   /**< Character storage. */
#define APX_VM_SCALAR_STORAGE_TYPE_BYTE ((scalar_storage_type_t)7u)   /**< Raw byte storage. */

/** Range-validation state tracked during APX VM serialization. */
typedef uint8_t apx_range_check_state_t;
#define APX_RANGE_CHECK_STATE_NOT_CHECKED ((apx_range_check_state_t)0u) /**< Range check not yet executed. */
#define APX_RANGE_CHECK_STATE_OK ((apx_range_check_state_t)1u)          /**< Value passed range check. */
#define APX_RANGE_CHECK_STATE_FAIL ((apx_range_check_state_t)2u)        /**< Value failed range check. */

#define APX_MAX_LOG_LEN 1024 /**< Maximum formatted log message length in bytes. */

#define APX_LOG_LABEL_MAX_LEN 16 /**< Maximum length of a log component label in bytes. */

#define APX_INVALID_CONNECTION_ID 0xFFFFFFFF /**< Sentinel value representing an invalid connection ID. */

#define APX_PORT_DATA_ADDRESS_START 0x0u          /**< RMFP start address for .out / .in port data files. */
#define APX_PORT_DATA_ADDRESS_ALIGNMENT 0x400u    /**< RMFP address alignment (1 KiB) for port data files. */
#define APX_DEFINITION_ADDRESS_START 0x4000000u   /**< RMFP start address (64 MiB) for .apx definition files. */
#define APX_DEFINITION_ADDRESS_ALIGNMENT 0x40000u /**< RMFP address alignment (256 KiB) for definition files. */
#define APX_PORT_COUNT_ADDRESS_START 0x8000000u   /**< RMFP start address (128 MiB) for .cout / .cin count files. */
#define APX_PORT_COUNT_ADDRESS_ALIGNMENT 0x400u   /**< RMFP address alignment (1 KiB) for port count files. */
#define APX_USER_DEFINED_ADDRESS_START 0x20000000u /**< RMFP start address (512 MiB) for user-defined files. */
#define APX_USER_DEFINED_ADDRESS_ALIGNMENT 0x1000u /**< RMFP address alignment (4 KiB) for user-defined files. */

/** Lifecycle synchronization state of a node's virtual RemoteFile. */
typedef uint8_t apx_data_state_t;
#define APX_DATA_STATE_INIT ((apx_data_state_t)0u)                           /**< Initial unsynchronized state. */
/** Client waiting for peer file publication. */
#define APX_DATA_STATE_WAITING_FOR_FILE_PUBLICATION ((apx_data_state_t)1u)
/** Server waiting for client file open request. */
#define APX_DATA_STATE_WAITING_FOR_FILE_OPEN_REQUEST ((apx_data_state_t)2u)
#define APX_DATA_STATE_WAITING_FOR_FILE_DATA ((apx_data_state_t)3u)          /**< Waiting for initial file payload. */
#define APX_DATA_STATE_SYNCHRONIZED ((apx_data_state_t)4u)                   /**< File synchronized and live. */
#define APX_DATA_STATE_FILE_REVOKED ((apx_data_state_t)5u)                   /**< File revoked by owner. */
#define APX_DATA_STATE_DISCONNECTED ((apx_data_state_t)6u)                   /**< Transport disconnected. */

/** Virtual file open request mode. */
typedef uint8_t apx_file_request_type_t;
#define APX_FILE_REQUEST_TYPE_MAPPING ((apx_file_request_type_t)0u)  /**< Live memory-mapped subscription. */
#define APX_FILE_REQUEST_TYPE_SNAPSHOT ((apx_file_request_type_t)1u) /**< One-shot snapshot read. */

/** Direction of a compiled APX VM bytecode program. */
typedef uint8_t apx_program_type_t;
#define APX_UNPACK_PROGRAM ((apx_program_type_t)0u) /**< Deserializes wire bytes into dtl_dv_t. */
#define APX_PACK_PROGRAM ((apx_program_type_t)1u)   /**< Serializes dtl_dv_t into wire bytes. */

/** Attribute parser state identifying the current APX attribute being parsed. */
typedef uint8_t apx_attribute_parse_type_t;
#define APX_ATTRIBUTE_PARSE_TYPE_NONE ((apx_attribute_parse_type_t)0u)             /**< No attribute active. */
#define APX_ATTRIBUTE_PARSE_TYPE_VALUE_TABLE ((apx_attribute_parse_type_t)1u)      /**< Value-table (VT) attribute. */
#define APX_ATTRIBUTE_PARSE_TYPE_RATIONAL_SCALING                                                                      \
  ((apx_attribute_parse_type_t)2u) /**< Rational scaling (RS) attribute. */
#define APX_ATTRIBUTE_PARSE_TYPE_INIT_VALUE ((apx_attribute_parse_type_t)3u) /**< Port initializer (:=) attribute. */
#define APX_ATTRIBUTE_PARSE_TYPE_PARAMETER ((apx_attribute_parse_type_t)4u) /**< Parameter (P) attribute. */
#define APX_ATTRIBUTE_PARSE_TYPE_QUEUE_LENGTH ((apx_attribute_parse_type_t)5u) /**< Queue length (Q[n]) attribute. */

/** Literal argument category parsed inside APX attributes. */
typedef uint8_t apx_argument_type_t;
#define APX_ARGUMENT_TYPE_INVALID ((apx_argument_type_t)0u) /**< Invalid or unparsed argument. */
#define APX_ARGUMENT_TYPE_INTEGER_LITERAL ((apx_argument_type_t)1u) /**< Integer literal argument. */
#define APX_ARGUMENT_TYPE_STRING_LITERAL ((apx_argument_type_t)2u) /**< Quoted string literal argument. */

/** Computation method category attached to a data type or port. */
typedef uint8_t apx_computation_type_t;
#define APX_COMPUTATION_TYPE_VALUE_TABLE ((apx_computation_type_t)0u) /**< Enumeration / value-table mapping. */
#define APX_COMPUTATION_TYPE_RATIONAL_SCALING ((apx_computation_type_t)1u) /**< Linear rational scaling formula. */

#define APX_RATIONAL_ARG_INDEX_0 0 /**< Rational scaling lower limit index. */
#define APX_RATIONAL_ARG_INDEX_1 1 /**< Rational scaling upper limit index. */
#define APX_RATIONAL_ARG_INDEX_2 2 /**< Rational scaling offset index. */
#define APX_RATIONAL_ARG_INDEX_3 3 /**< Rational scaling numerator index. */
#define APX_RATIONAL_ARG_INDEX_4 4 /**< Rational scaling denominator index. */
#define APX_RATIONAL_ARG_INDEX_5 5 /**< Rational scaling unit string index. */

/** Port connector lifecycle transition event kind. */
typedef uint8_t apx_port_connector_event_t;
#define APX_PORT_CONNECTED_EVENT ((apx_port_connector_event_t)0u) /**< Port connected to peer(s). */
#define APX_PORT_DISCONNECTED_EVENT ((apx_port_connector_event_t)1u) /**< Port disconnected from peer(s). */

/** Server policy for resolving multiple provide ports sharing an identical signature. */
typedef uint8_t apx_multiple_provider_policy_t;
#define APX_MULTIPLE_PROVIDER_POLICY_FIRST                                                                             \
  ((apx_multiple_provider_policy_t)0u) /**< Earliest provider keeps ownership. */
#define APX_MULTIPLE_PROVIDER_POLICY_LAST ((apx_multiple_provider_policy_t)1u) /**< Newest provider takes over. */

/** Reason why a port's active provider changed on the server. */
typedef uint8_t apx_provider_change_reason_t;
#define APX_PROVIDER_CHANGE_DISCONNECT ((apx_provider_change_reason_t)0u) /**< Previous provider disconnected. */
#define APX_PROVIDER_CHANGE_TAKEOVER                                                                                   \
  ((apx_provider_change_reason_t)1u) /**< New provider took over under LAST policy. */

/** Server connection lifecycle state. */
typedef uint8_t apx_connection_state_t;
#define APX_CONNECTION_STATE_CREATED ((apx_connection_state_t)0u) /**< Allocated, not yet started. */
#define APX_CONNECTION_STATE_CONNECTING ((apx_connection_state_t)1u) /**< Awaiting RMFP greeting handshake. */
#define APX_CONNECTION_STATE_ACCEPTED ((apx_connection_state_t)2u) /**< Handshake completed and active. */
#define APX_CONNECTION_STATE_CLOSED ((apx_connection_state_t)3u) /**< Disconnected / closing. */


// Shared library visibility (needs more work)

#if __GNUC__ >= 4
# define DLL_PUBLIC __attribute__((visibility("default"))) /**< Exports a symbol from a shared library. */
# define DLL_LOCAL __attribute__((visibility("hidden"))) /**< Hides a symbol within a shared library. */
#else
# define DLL_PUBLIC /**< Exports a symbol from a shared library. */
# define DLL_LOCAL /**< Hides a symbol within a shared library. */
#endif

#ifdef __cplusplus
}
#endif

#endif // APX_TYPES_H
