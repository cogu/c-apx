/*****************************************************************************
 * \file      error.h
 * \author    Conny Gustafsson
 * \date      2017-02-20
 * \brief     APX error codes
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ERROR_H
#define APX_ERROR_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
/** Standardized signed 32-bit status code returned by APX API functions (0 indicates success). */
typedef int32_t apx_error_t;

/**
 * \defgroup apx_error_codes APX Error Codes
 * Standardized error codes returned across client, server, parser, compiler, VM, and RemoteFile APIs.
 * @{
 */
#define APX_GENERIC_ERROR -1                       /**< Unspecified generic failure. */
#define APX_NO_ERROR 0                             /**< Operation succeeded. */
#define APX_INVALID_ARGUMENT_ERROR 1               /**< One or more arguments are NULL or invalid. */
#define APX_MEM_ERROR 2                            /**< Heap memory allocation failure. */
#define APX_PARSE_ERROR 3                          /**< APX IDL syntax or token parsing failure. */
#define APX_DATA_SIGNATURE_ERROR 4                 /**< Malformed APX data signature. */
#define APX_PORT_SIGNATURE_ERROR 5                 /**< Malformed APX port signature. */
#define APX_INTERNAL_ERROR 6                       /**< Unexpected internal invariant violation. */
#define APX_LENGTH_ERROR 7                         /**< Length limit exceeded or mismatched. */
#define APX_ELEMENT_TYPE_ERROR 8                   /**< Unsupported or mismatched data element type. */
#define APX_UNSUPPORTED_ERROR 10                   /**< Feature or protocol combination is not supported. */
#define APX_NOT_IMPLEMENTED_ERROR 11               /**< Feature is not implemented on this build/platform. */
#define APX_NOT_FOUND_ERROR 12                     /**< Requested item, field, or entry was not found. */
#define APX_UNMATCHED_BRACE_ERROR 13               /**< Unmatched '{' or '}' in APX definition. */
#define APX_UNMATCHED_BRACKET_ERROR 14             /**< Unmatched '[' or ']' in APX definition. */
#define APX_UNMATCHED_STRING_ERROR 15              /**< Unterminated string literal in APX definition. */
#define APX_INVALID_TYPE_REF_ERROR 16              /**< Type reference refers to an unknown type ID or name. */
#define APX_EXPECTED_BRACKET_ERROR 17              /**< Missing expected '[' or ']' token. */
#define APX_INVALID_ATTRIBUTE_ERROR 18             /**< Malformed or disallowed port/type attribute. */
#define APX_TOO_MANY_NODES_ERROR 19                /**< Node count exceeded configured limit. */
#define APX_NODE_MISSING_ERROR 20                  /**< Expected APX node declaration is missing. */
#define APX_NODE_ALREADY_EXISTS_ERROR 21           /**< Duplicate node name on the same connection. */
#define APX_TYPE_ALREADY_EXIST_ERROR 22            /**< Duplicate data type name within a node. */
#define APX_PORT_ALREADY_EXIST_ERROR 23            /**< Duplicate port name within a node. */
#define APX_FILE_ALREADY_EXISTS_ERROR 24           /**< Virtual file already exists at this name or address. */
#define APX_MISSING_BUFFER_ERROR 25                /**< Required read or write buffer has not been set. */
#define APX_MISSING_FILE_ERROR 26                  /**< Expected virtual RemoteFile is missing. */
#define APX_NAME_MISSING_ERROR 27                  /**< Required identifier or name string is empty or missing. */
#define APX_NAME_TOO_LONG_ERROR 28                 /**< Identifier or virtual file name exceeds maximum length. */
#define APX_THREAD_CREATE_ERROR 29                 /**< Failed to spawn OS worker thread. */
#define APX_THREAD_JOIN_ERROR 30                   /**< Failed to join OS worker thread. */
#define APX_THREAD_JOIN_TIMEOUT_ERROR 31           /**< Timed out waiting for OS worker thread exit. */
#define APX_FILE_TOO_LARGE_ERROR 32                /**< Virtual file exceeds maximum allowed size. */
#define APX_MSG_TOO_LARGE_ERROR 33                 /**< Framed RemoteFile message exceeds maximum size. */
#define APX_CONNECTION_ERROR 34                    /**< Transport socket connection failed. */
#define APX_TRANSMIT_ERROR 35                      /**< Transport transmit/write failure. */
#define APX_NULL_PTR_ERROR 36                      /**< Unexpected NULL pointer encountered. */
#define APX_BUFFER_BOUNDARY_ERROR 37               /**< Read or write would exceed buffer bounds. */
#define APX_BUFFER_FULL_ERROR 38                   /**< Destination buffer or transfer budget is full. */
#define APX_QUEUE_FULL_ERROR 39                    /**< Internal event/command queue or port queue is full. */
#define APX_DATA_NOT_PROCESSED_ERROR 40            /**< Received data could not be processed. */
#define APX_PACK_ERROR 41                          /**< Error while serializing port data. */
#define APX_UNPACK_ERROR 42                        /**< Error while deserializing port data. */
#define APX_READ_ERROR 43                          /**< Failed to read file or buffer data. */
#define APX_INVALID_MSG_ERROR 44                   /**< Malformed RemoteFile protocol message. */
#define APX_UNEXPECTED_DATA_ERROR 45               /**< Trailing or unexpected bytes encountered. */
#define APX_INVALID_PROGRAM_ERROR 46               /**< Invalid or corrupt APX VM bytecode program. */
#define APX_INVALID_STATE_ERROR 47                 /**< Operation is not valid in the current lifecycle state. */
#define APX_INVALID_INSTRUCTION_ERROR 48           /**< Unknown or illegal APX VM bytecode opcode. */
#define APX_FILE_NOT_FOUND_ERROR 49                /**< File could not be opened or located. */
#define APX_MISSING_KEY_ERROR 50                   /**< Required record field or JSON key is missing. */
#define APX_INVALID_OPEN_HANDLER_ERROR 51          /**< Missing or invalid file-open notification handler. */
#define APX_INVALID_WRITE_HANDLER_ERROR 52         /**< Missing or invalid file-write notification handler. */
#define APX_INVALID_WRITE_ERROR 53                 /**< Invalid write target or offset on virtual file. */
#define APX_INVALID_FILE_ERROR 54                  /**< Invalid or unsupported virtual file object. */
#define APX_INIT_VALUE_ERROR 55                    /**< Malformed or incompatible port initial value. */
#define APX_INVALID_ADDRESS_ERROR 56               /**< Invalid or unmapped RemoteFile address. */
#define APX_FILE_NOT_OPEN_ERROR 57                 /**< Attempted I/O on a closed virtual file. */
#define APX_BUSY_ERROR 58                          /**< Resource is temporarily busy. */
#define APX_DATA_NOT_COMPLETE_ERROR 59             /**< Incomplete multi-part data transfer. */
#define APX_NOT_CONNECTED_ERROR 60                 /**< Operation requires an active server connection. */
#define APX_INVALID_NAME_ERROR 61                  /**< Invalid node, port, or file name (e.g. bad UTF-8 or path). */
#define APX_INVALID_PORT_HANDLE_ERROR 62           /**< Port handle is invalid or belongs to wrong direction. */
#define APX_STRAY_CHARACTERS_AFTER_PARSE_ERROR 63  /**< Unexpected trailing characters after parsed construct. */
#define APX_EMPTY_RECORD_ERROR 64                  /**< Record declaration contains no fields. */
#define APX_INVALID_HEADER_ERROR 65                /**< Invalid RMFP greeting or zlib stream header. */
#define APX_UNEXPECTED_END_ERROR 66                /**< Premature end of stream, buffer, or input. */
#define APX_VALUE_TYPE_ERROR 67                    /**< Dynamic value type does not match port type. */
#define APX_VALUE_RANGE_ERROR 68                   /**< Numeric value falls outside declared min/max limits. */
#define APX_VALUE_CONVERSION_ERROR 69 /**< Value could not be converted (e.g. invalid UTF-8 or overflow). */
#define APX_VALUE_LENGTH_ERROR 70 /**< String, array, or byte-array length violates port bounds. */
#define APX_NUMBER_TOO_LARGE_ERROR 71 /**< Numeric literal overflows target integer width. */
#define APX_VERSION_ERROR 72 /**< Unsupported APX IDL or protocol version. */
#define APX_TOO_MANY_PORTS_ERROR 73 /**< Port count exceeds maximum allowed per node. */
#define APX_FILE_CREATE_ERROR 74 /**< Failed to create local file or virtual file. */
#define APX_TOO_MANY_REFERENCES_ERROR 75 /**< Type-reference chain exceeded MAX_TYPE_REF_FOLLOW_COUNT. */
#define APX_INDEX_ERROR 76 /**< Array or table index out of bounds. */
#define APX_SEMAPHORE_ERROR 77 /**< OS semaphore initialization or wait failure. */
#define APX_NOT_A_DIRECTORY_ERROR 78 /**< Expected directory path is not a directory. */
#define APX_SIGNATURE_MISSING_ERROR 79 /**< Signed definitions are required but node is unsigned. */
#define APX_SIGNATURE_VERIFICATION_ERROR 80 /**< Cryptographic ECDSA P-256 signature verification failed. */
#define APX_TIMEOUT_ERROR 81 /**< Operation or handshake timed out. */
#define APX_AMBIGUOUS_NODE_ERROR 82 /**< Multiple nodes match an unqualified port or node lookup. */
#define APX_FILE_WRITE_ERROR 83 /**< Failed to write to filesystem file. */
#define APX_COMPRESSION_ERROR 84 /**< DEFLATE compression failure. */
#define APX_DECOMPRESSION_ERROR 85 /**< DEFLATE decompression failure. */
#define APX_CHECKSUM_ERROR 86 /**< SHA-256 digest or zlib Adler-32 checksum mismatch. */
#define APX_FILE_NOT_COMPLETE_ERROR 87 /**< Virtual file transfer has not completed. */
/** @} */

//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Translates an apx_error_t status code into a static human-readable description string.
 *
 * \param error_code APX error code to translate.
 * \return Static null-terminated description string (never NULL).
 */
const char *apx_strerror(apx_error_t error_code);

#ifdef __cplusplus
}
#endif

#endif // APX_ERROR_H
