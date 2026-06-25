// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once
#include <forward_list>
#include <list>
#include <map>
#include <deque>
#include "runtime_core/protocol/http/http_service_factory.h"

#include "runtime_core/export.h"


#include "runtime_core/protocol/http/i_url_proc.h"
#include "runtime_core/protocol/http/handle_stream/i_handle_stream.h"
#include "runtime_core/protocol/http/http_common.h"
#include "runtime_core/reactor/service_reactor.h"
#include "runtime_core/reactor/reactor_handler.h"


namespace runtime
{
    class CServerHttpHandler;
    class CNestServerHttpService;

    class RUNTIME_CORE_EXPORT CServerHttpDispatcher final : public runtime::ServiceReactor
    {
        static constexpr std::int32_t TIME_OUT_VALUE = 30;

    public:
        class RUNTIME_CORE_EXPORT INestServerHttpServiceFactory
        {
        public:
            virtual ~INestServerHttpServiceFactory() noexcept;
            virtual CNestServerHttpService* CreateNestServerHttpService() noexcept = 0;
        };

        class CRegistereServerHttpServiceMsg
        {
        public:
            static constexpr std::uint16_t MSG_TYPE = static_cast<std::uint16_t>(runtime::http_msg_types::EN_REGISTER_SERVER_HTTP_SERVICE_MSG);


            std::uint32_t m_nSysID;
            INestServerHttpServiceFactory* m_pServiceFactory;
        };

        static std::int32_t RegisterNestServerHttpService(INestServerHttpServiceFactory* pHttpServiceFactory, std::uint16_t nTaskType = runtime::EN_SERVICE_CONTAINER_TYPE) noexcept;

#if defined(ENABLE_SSL) && ENABLE_SSL
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsuggest-override"
#endif
        
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

        void OnSdpMsg(CNewHttpsReqMsg& msg) noexcept;
#else
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsuggest-override"
#endif
        
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
#endif

        void OnHttpProcErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept;
        void OnHttpReadErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept;
        void OnTimerOutMsg(CServerHttpHandler* pServerHttpHandler) noexcept;
        void OnHttpErrorImpl(CServerHttpHandler* pServerHttpHandler) noexcept;

        IServerUrlProc* GetUrlProc(HttpBuffer& uri, std::uint16_t nPortNo) noexcept;

        std::int32_t OnExit() noexcept override;

        runtime::ServiceReactor::ChannelHandler* AllocateChannelServiceHandler() noexcept override;
        void getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept override;
        void processMessage(MessagePtr message) noexcept;

        void setTaskType([[maybe_unused]] std::uint16_t type) noexcept {}
        void setTaskID([[maybe_unused]] std::uint16_t id) noexcept {}
        void OnHttpAccept(runtime::socket::handle_type handle, std::uint16_t nPortNo) noexcept;
        void OnHttpAcceptSocket(runtime::socket::UniqueSocket&& socket, std::uint16_t nPortNo) noexcept;
        void UnRegisterService(CNestServerHttpService* pHttpService) noexcept;

        void OnSdpMsg(CAcceptNewHttpRequestMsg& msg) noexcept;
        void OnSdpMsg(const CRegistereServerHttpServiceMsg& msg) noexcept;

    private:
        void ReleaseHandler(CServerHttpHandler* pServerHttpHandler) noexcept;
        std::int32_t OnRegisterService(CNestServerHttpService* pHttpService) noexcept;
        static std::int32_t TrimLastUrlPath(RuntimeString& rStrUrl) noexcept;
        void OnAccept(IHandleStream* pHandleStream, std::uint16_t nPortNo) noexcept;

    public:
        // Expose registration to plugins (thin wrapper around OnRegisterService).
        std::int32_t RegisterHttpService(CNestServerHttpService* pHttpService) noexcept
        {
            return OnRegisterService(pHttpService);
        }

        struct UrlProcDeleter
        {
            void operator()(IServerUrlProc* pUrlProc) const noexcept
            {
                if (pUrlProc)
                {
                    delete pUrlProc;
                }
            }
        };
        using UrlProcPtr = std::unique_ptr<IServerUrlProc, UrlProcDeleter>;
        using url_service_map_type = std::map<RuntimeString, UrlProcPtr>;

        url_service_map_type m_mapUrlProc;
    };

    RUNTIME_CORE_EXPORT std::int32_t RegisterServerHttpDispatcher(std::uint16_t nTaskType = runtime::EN_SERVICE_CONTAINER_TYPE) noexcept;
} // namespace runtime
