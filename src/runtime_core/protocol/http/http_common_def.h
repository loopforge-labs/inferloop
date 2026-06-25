// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#define DEF_APP_JSON_STRING "application/json"
#define DEF_APP_URL_STRING "application/x-www-form-urlencoded"
#define DEF_APP_XML_STRING "application/xml"
#define DEF_APP_TEXT_STRING "text/plain"

#define DEF_HTTP11_VERSION "HTTP/1.1"
#define DEF_HTTP10_VERSION "HTTP/1.0"
#define DEF_CONNECTION_STRING "Connection"
#define DEF_KEEP_ALIVE_STRING "keep-alive"
#define DEF_CLOSE_STRING "close"
#define DEF_CONTENT_LENGTH_STRING "Content-Length"
#define DEF_HOST_STRING "Host"
#define DEF_LOCATION_STRING "Location"
#define DEF_TRANSFER_ENCODING_STRING "Transfer-Encoding"
#define DEF_CHUNKED_STRING "chunked"
#define DEF_CONTENT_TYPE_STRING "Content-Type"
#define DEF_CONTENT_DISPOSITION_STRING "Content-Disposition"
#define DEF_CHARSET_STRING "charset"
#define DEF_UTF8_CHARSET "UTF-8"
#define DEF_MIME_VERSION_STRING "MIME-Version"
#define DEF_MULTIPART_PART "multipart"
#define DEF_MULTIPART_STRING "multipart/mixed"
#define DEF_BOUNDARY_STRING "boundary"
#define DEF_START_STRING "start"
#define DEF_TYPE_STRING "type"
#define DEF_NAME_STRING "name"
#define DEF_CONTENT_ID_STRING "Content-ID"
#define DEF_TEXT_XML_STRING "text/xml"
#define DEF_APP_XML_STRING "application/xml"
#define DEF_APP_SOAP_XML_STRING "application/soap+xml"

#define DEF_POST_METHOD "POST"
#define DEF_GET_METHOD "GET"
#define DEF_PUT_METHOD "PUT"
#define DEF_DELETE_METHOD "DELETE"
#define DEF_OPTIONS_METHOD "OPTIONS"

namespace runtime
{
    enum EN_HTTP_METHOD
    {
        POST_METHOD = 1,
        GET_METHOD,
        PUT_METHOD,
        DELETE_METHOD,
        OPTIONS_METHOD
    };
} // namespace runtime
#define IS_HTTP_SUCCESS(RSP_CODE) ((RSP_CODE >= 200) && (RSP_CODE < 300))
#define IS_HTTP_ERROR(RSP_CODE) ((RSP_CODE < 200) || (RSP_CODE >= 300))
#define IS_END_OF_LINE(psz) (('\r' == *(psz)) && ('\n' == *((psz) + 1)))

#define RUNTIME_CORE_ADD_STRING(BUF, STR)             \
    std::memcpy(BUF, STR, RUNTIME_CORE_STR_LEN(STR)); \
    BUF += RUNTIME_CORE_STR_LEN(STR)
// end of macro