// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>

#include "runtime_core/message_encoding/serialization_codec.h"

#include "common/ifl_inferloop_id_def.h"

namespace INFERLOOP
{
    namespace detail
    {
        template <typename... Args>
        void addSerializedSize(std::size_t& size, Args&... args) noexcept
        {
            (runtime::getSerializedSize(size, args), ...);
        }

        template <typename ENCODER_TYPE, typename... Args>
        void encodeAll(char*& buf, Args&... args) noexcept
        {
            (runtime::encodeValue<ENCODER_TYPE>(buf, args), ...);
        }

        template <typename DECODER_TYPE, typename... Args>
        std::int32_t decodeAll(runtime::DecodeContext& cxt, Args&... args) noexcept
        {
            return ((runtime::decodeValue<DECODER_TYPE>(args, cxt) == 0) && ...) ? 0 : -1;
        }

        template <typename DECODER_TYPE, typename... Args>
        std::int32_t destroyAll(runtime::DecodeContext& cxt, Args&... args) noexcept
        {
            return ((runtime::destroyValue<DECODER_TYPE>(args, cxt) == 0) && ...) ? 0 : -1;
        }
    } // namespace detail

    enum EInferStatus : std::int32_t
    {
        EN_STATUS_OK                 = 0,
        EN_STATUS_ABLATION_EVICTED   = -1,
        EN_STATUS_KV_OVERFLOW_REJECT = -2,
        EN_STATUS_DECODE_FAIL        = -3,
        EN_STATUS_SEND_FAIL          = -4,
        EN_STATUS_PREEMPTED          = -5,
        EN_STATUS_QUEUE_TIMEOUT      = -6,
        EN_STATUS_QUEUE_FULL         = -7,
        EN_STATUS_DEADLINE_EXCEEDED  = -8,
    };

    inline const char* InferStatusName(const std::int32_t status) noexcept
    {
        switch (status)
        {
        case EN_STATUS_OK:                 return "ok";
        case EN_STATUS_ABLATION_EVICTED:   return "ablation_evicted";
        case EN_STATUS_KV_OVERFLOW_REJECT: return "kv_overflow_reject";
        case EN_STATUS_DECODE_FAIL:        return "decode_fail";
        case EN_STATUS_SEND_FAIL:          return "send_fail";
        case EN_STATUS_PREEMPTED:          return "preempted";
        case EN_STATUS_QUEUE_TIMEOUT:      return "queue_timeout";
        case EN_STATUS_QUEUE_FULL:         return "queue_full";
        case EN_STATUS_DEADLINE_EXCEEDED:  return "deadline_exceeded";
        default:                           return "unknown";
        }
    }

    class CInferReqMsg
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = EN_INFER_REQ_MSG;

        void getSerializedSize(std::size_t& size) noexcept
        {
            detail::addSerializedSize(size, m_requestId, m_maxNewTokens, m_promptTokens, m_submitTsUs, m_deadlineBudgetUs);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            detail::encodeAll<ENCODER_TYPE>(buf, m_requestId, m_maxNewTokens, m_promptTokens, m_submitTsUs, m_deadlineBudgetUs);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::decodeAll<DECODER_TYPE>(cxt, m_requestId, m_maxNewTokens, m_promptTokens, m_submitTsUs, m_deadlineBudgetUs);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::destroyAll<DECODER_TYPE>(cxt, m_requestId, m_maxNewTokens, m_promptTokens, m_submitTsUs, m_deadlineBudgetUs);
        }

        std::uint64_t m_requestId{0};
        std::uint32_t m_maxNewTokens{128};
        std::uint32_t m_promptTokens{256};
        std::uint64_t m_submitTsUs{0};
        std::uint64_t m_deadlineBudgetUs{0};
    };

    class CTokenMsg
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = EN_TOKEN_MSG;

        void getSerializedSize(std::size_t& size) noexcept
        {
            detail::addSerializedSize(size, m_requestId, m_tokenText, m_isLast, m_ttftUs);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            detail::encodeAll<ENCODER_TYPE>(buf, m_requestId, m_tokenText, m_isLast, m_ttftUs);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::decodeAll<DECODER_TYPE>(cxt, m_requestId, m_tokenText, m_isLast, m_ttftUs);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::destroyAll<DECODER_TYPE>(cxt, m_requestId, m_tokenText, m_isLast, m_ttftUs);
        }

        std::uint64_t m_requestId{0};
        runtime::RuntimeString m_tokenText;
        std::int32_t m_isLast{0};
        std::uint64_t m_ttftUs{0};
    };

    class CServerCreditMsg
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = EN_SERVER_CREDIT_MSG;

        void getSerializedSize(std::size_t& size) noexcept
        {
            detail::addSerializedSize(size,
                                      m_maxQueueSlots, m_queueSlotsRemaining,
                                      m_totalTaskCapacity, m_totalTasksInSystem,
                                      m_lastDecodeStepUs, m_activeCount, m_queuedCount);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            detail::encodeAll<ENCODER_TYPE>(buf,
                                            m_maxQueueSlots, m_queueSlotsRemaining,
                                            m_totalTaskCapacity, m_totalTasksInSystem,
                                            m_lastDecodeStepUs, m_activeCount, m_queuedCount);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::decodeAll<DECODER_TYPE>(cxt,
                                                   m_maxQueueSlots, m_queueSlotsRemaining,
                                                   m_totalTaskCapacity, m_totalTasksInSystem,
                                                   m_lastDecodeStepUs, m_activeCount, m_queuedCount);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::destroyAll<DECODER_TYPE>(cxt,
                                                    m_maxQueueSlots, m_queueSlotsRemaining,
                                                    m_totalTaskCapacity, m_totalTasksInSystem,
                                                    m_lastDecodeStepUs, m_activeCount, m_queuedCount);
        }

        std::uint32_t m_maxQueueSlots{0};
        std::uint32_t m_queueSlotsRemaining{0};
        std::uint32_t m_totalTaskCapacity{0};
        std::uint32_t m_totalTasksInSystem{0};
        std::uint64_t m_lastDecodeStepUs{0};
        std::uint32_t m_activeCount{0};
        std::uint32_t m_queuedCount{0};
    };

    class CInferRspMsg
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = EN_INFER_RSP_MSG;

        void getSerializedSize(std::size_t& size) noexcept
        {
            detail::addSerializedSize(size,
                                      m_requestId, m_statusCode, m_admitTsUs, m_ttftUs, m_e2eUs,
                                      m_tokenCount, m_itlUs, m_lastDecodeStepUs, m_queueSlotsRemaining,
                                      m_totalTaskCapacity, m_totalTasksInSystem, m_activeCount, m_queuedCount);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            detail::encodeAll<ENCODER_TYPE>(buf,
                                            m_requestId, m_statusCode, m_admitTsUs, m_ttftUs, m_e2eUs,
                                            m_tokenCount, m_itlUs, m_lastDecodeStepUs, m_queueSlotsRemaining,
                                            m_totalTaskCapacity, m_totalTasksInSystem, m_activeCount, m_queuedCount);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::decodeAll<DECODER_TYPE>(cxt,
                                                   m_requestId, m_statusCode, m_admitTsUs, m_ttftUs, m_e2eUs,
                                                   m_tokenCount, m_itlUs, m_lastDecodeStepUs, m_queueSlotsRemaining,
                                                   m_totalTaskCapacity, m_totalTasksInSystem, m_activeCount, m_queuedCount);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::destroyAll<DECODER_TYPE>(cxt,
                                                    m_requestId, m_statusCode, m_admitTsUs, m_ttftUs, m_e2eUs,
                                                    m_tokenCount, m_itlUs, m_lastDecodeStepUs, m_queueSlotsRemaining,
                                                    m_totalTaskCapacity, m_totalTasksInSystem, m_activeCount, m_queuedCount);
        }

        std::uint64_t m_requestId{0};
        std::int32_t m_statusCode{0};
        std::uint64_t m_admitTsUs{0};
        std::uint64_t m_ttftUs{0};
        std::uint64_t m_e2eUs{0};
        std::uint32_t m_tokenCount{0};
        std::uint64_t m_itlUs{0};
        std::uint64_t m_lastDecodeStepUs{0};
        std::uint32_t m_queueSlotsRemaining{0};
        std::uint32_t m_totalTaskCapacity{0};
        std::uint32_t m_totalTasksInSystem{0};
        std::uint32_t m_activeCount{0};
        std::uint32_t m_queuedCount{0};
    };

    class CGpuSubmitMsg
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = EN_GPU_SUBMIT_MSG;

        void getSerializedSize(std::size_t& size) noexcept
        {
            detail::addSerializedSize(size,
                                      m_requestId, m_maxNewTokens, m_promptTokens, m_submitTsUs,
                                      m_reservedKvBytes, m_reservedTokens, m_srcServiceType, m_srcServiceId,
                                      m_deadlineBudgetUs);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            detail::encodeAll<ENCODER_TYPE>(buf,
                                            m_requestId, m_maxNewTokens, m_promptTokens, m_submitTsUs,
                                            m_reservedKvBytes, m_reservedTokens, m_srcServiceType, m_srcServiceId,
                                            m_deadlineBudgetUs);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::decodeAll<DECODER_TYPE>(cxt,
                                                   m_requestId, m_maxNewTokens, m_promptTokens, m_submitTsUs,
                                                   m_reservedKvBytes, m_reservedTokens, m_srcServiceType, m_srcServiceId,
                                                   m_deadlineBudgetUs);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::destroyAll<DECODER_TYPE>(cxt,
                                                    m_requestId, m_maxNewTokens, m_promptTokens, m_submitTsUs,
                                                    m_reservedKvBytes, m_reservedTokens, m_srcServiceType, m_srcServiceId,
                                                    m_deadlineBudgetUs);
        }

        std::uint64_t m_requestId{0};
        std::uint32_t m_maxNewTokens{128};
        std::uint32_t m_promptTokens{256};
        std::uint64_t m_submitTsUs{0};
        std::uint64_t m_reservedKvBytes{0};
        std::uint32_t m_reservedTokens{0};
        std::uint16_t m_srcServiceType{0};
        std::uint16_t m_srcServiceId{0};
        std::uint64_t m_deadlineBudgetUs{0};
    };

    class CGpuCompleteMsg
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = EN_GPU_COMPLETE_MSG;

        void getSerializedSize(std::size_t& size) noexcept
        {
            detail::addSerializedSize(size,
                                      m_requestId, m_statusCode, m_ttftUs, m_e2eUs, m_tokenCount,
                                      m_itlUs, m_lastDecodeStepUs, m_queueSlotsRemaining,
                                      m_totalTaskCapacity, m_totalTasksInSystem, m_activeCount, m_queuedCount);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            detail::encodeAll<ENCODER_TYPE>(buf,
                                            m_requestId, m_statusCode, m_ttftUs, m_e2eUs, m_tokenCount,
                                            m_itlUs, m_lastDecodeStepUs, m_queueSlotsRemaining,
                                            m_totalTaskCapacity, m_totalTasksInSystem, m_activeCount, m_queuedCount);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::decodeAll<DECODER_TYPE>(cxt,
                                                   m_requestId, m_statusCode, m_ttftUs, m_e2eUs, m_tokenCount,
                                                   m_itlUs, m_lastDecodeStepUs, m_queueSlotsRemaining,
                                                   m_totalTaskCapacity, m_totalTasksInSystem, m_activeCount, m_queuedCount);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::destroyAll<DECODER_TYPE>(cxt,
                                                    m_requestId, m_statusCode, m_ttftUs, m_e2eUs, m_tokenCount,
                                                    m_itlUs, m_lastDecodeStepUs, m_queueSlotsRemaining,
                                                    m_totalTaskCapacity, m_totalTasksInSystem, m_activeCount, m_queuedCount);
        }

        std::uint64_t m_requestId{0};
        std::int32_t m_statusCode{0};
        std::uint64_t m_ttftUs{0};
        std::uint64_t m_e2eUs{0};
        std::uint32_t m_tokenCount{0};
        std::uint64_t m_itlUs{0};
        std::uint64_t m_lastDecodeStepUs{0};
        std::uint32_t m_queueSlotsRemaining{0};
        std::uint32_t m_totalTaskCapacity{0};
        std::uint32_t m_totalTasksInSystem{0};
        std::uint32_t m_activeCount{0};
        std::uint32_t m_queuedCount{0};
    };

    class CGpuFirstTokenMsg
    {
    public:
        static constexpr std::uint16_t MSG_TYPE = EN_GPU_FIRST_TOKEN_MSG;

        void getSerializedSize(std::size_t& size) noexcept
        {
            detail::addSerializedSize(size, m_requestId, m_srcServiceType, m_srcServiceId);
        }

        template <typename ENCODER_TYPE>
        void encodeValue(char*& buf) noexcept
        {
            detail::encodeAll<ENCODER_TYPE>(buf, m_requestId, m_srcServiceType, m_srcServiceId);
        }

        template <typename DECODER_TYPE>
        std::int32_t decodeValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::decodeAll<DECODER_TYPE>(cxt, m_requestId, m_srcServiceType, m_srcServiceId);
        }

        template <typename DECODER_TYPE>
        std::int32_t destroyValue(runtime::DecodeContext& cxt) noexcept
        {
            return detail::destroyAll<DECODER_TYPE>(cxt, m_requestId, m_srcServiceType, m_srcServiceId);
        }

        std::uint64_t m_requestId{0};
        std::uint16_t m_srcServiceType{0};
        std::uint16_t m_srcServiceId{0};
    };

    struct CInferHttpReq
    {
        runtime::RuntimeString model;
        std::int32_t stream{0};
        std::int32_t max_tokens{128};
        std::int32_t deadline_budget_ms{0};
    };

    struct CInferHttpRsp
    {
        std::uint64_t request_id{0};
        std::int32_t status{0};
        std::uint64_t ttft_us{0};
        std::uint64_t e2e_us{0};
    };
} // namespace INFERLOOP
