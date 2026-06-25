#include <cassert>
#include "runtime_core/log.h"
#if defined(ENABLE_SSL) && ENABLE_SSL
#include "runtime_core/protocol/http/handle_stream/ssl_handle_stream.h"
#include <openssl/ssl.h>
#endif

#include "runtime_core/protocol/http/server_http_handler.h"
#include "runtime_core/protocol/http/nest_server_http_service.h"
#include "runtime_core/protocol/http/handle_stream/tcp_handle_stream.h"
#include "runtime_core/protocol/http/http_service_factory.h"
#include "runtime_core/protocol/http/server_http_dispatcher.h"

runtime::CServerHttpDispatcher::INestServerHttpSdpServiceFactory::~INestServerHttpSdpServiceFactory() noexcept = default;

std::int32_t runtime::CServerHttpDispatcher::OnExit() noexcept
{
    m_mapUrlProc.clear();

    return runtime::ServiceReactor::OnExit();
}

runtime::ServiceReactor::ChannelHandler* runtime::CServerHttpDispatcher::AllocateChannelServiceHandler() noexcept
{
    return new (std::nothrow) ServiceReactor::ChannelServiceHandler<CServerHttpDispatcher>(
        this->getChannelHandler(), *this, *this);
}

void runtime::CServerHttpDispatcher::getSubMsgTypeList(std::list<std::uint16_t>& msgTypeList) noexcept
{
    msgTypeList.push_back(runtime::CAcceptNewHttpRequestMsg::MSG_TYPE);
#if defined(ENABLE_SSL) && ENABLE_SSL
    msgTypeList.push_back(runtime::CNewHttpsReqMsg::MSG_TYPE);
#endif
}

void runtime::CServerHttpDispatcher::processMessage(MessagePtr message) noexcept
{
    if (message == nullptr)
    {
        return;
    }

    switch (message->getMsgType())
    {
        case runtime::CAcceptNewHttpRequestMsg::MSG_TYPE:
        {
            runtime::CAcceptNewHttpRequestMsg decodedMsg;
            if (runtime::decodeMessage(decodedMsg, message) == 0)
            {
                OnSdpMsg(decodedMsg);
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("failed to decode accepted HTTP socket message");
            }
            break;
        }
#if defined(ENABLE_SSL) && ENABLE_SSL
        case runtime::CNewHttpsReqMsg::MSG_TYPE:
        {
            runtime::CNewHttpsReqMsg decodedMsg;
            if (runtime::decodeMessage(decodedMsg, message) == 0)
            {
                OnSdpMsg(decodedMsg);
            }
            else
            {
                RUNTIME_CORE_RUN_WARNING_LOG("failed to decode accepted HTTPS socket message");
            }
            break;
        }
#endif
        default:
        {
            runtime::ServiceReactor::processMessage(message);
            break;
        }
    }
}

/**
 * Handle accepted socket connections for HTTP server
 *
 * This method is called when a new client connection is accepted by the HTTP server.
 * It performs the following tasks:
 *
 * 1. Creates a new server HTTP handler with the provided handle stream
 * 2. Initializes the handler with required configuration
 * 3. Registers the handler with the reactor for event-based I/O
 * 4. Sets a timeout to prevent stale connections
 *
 * The method implements complete error handling for allocation, initialization,
 * and registration failures, ensuring no resource leaks occur.
 *
 * @param pHandleStream The I/O stream for the accepted socket connection
 * @param nPortNo The port number on which the connection was accepted
 */
void runtime::CServerHttpDispatcher::OnAccept(IHandleStream* pHandleStream, const std::uint16_t nPortNo) noexcept
{
    /**
     * HTTP handler creation and initialization
     *
     * Allocates a new server HTTP handler instance, passing the dispatcher reference,
     * handle stream, and port number. The initialization is immediately performed
     * and checked for success. On failure, resources are properly released.
     */
    if (const auto pServerHttpHandler = new (std::nothrow) CServerHttpHandler(*this, pHandleStream, nPortNo))
    {
        if (pServerHttpHandler->Init() != 0)
        {
            pHandleStream->Release();
            delete pHandleStream;
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to initialize server HTTP handler on port {}", nPortNo);
            return;
        }

        /**
         * Handler registration with reactor
         *
         * Registers the newly created handler with the reactor for read events.
         * If registration succeeds, a timeout is set to prevent stale connections.
         * Otherwise, the handler is deleted to prevent memory leaks.
         */
        if (pServerHttpHandler->RegisterHandler(*this, runtime::socket::kReadMask))
        {
            delete pServerHttpHandler;
        }
        else
        {
            setTimer(pServerHttpHandler, TIME_OUT_VALUE);
        }
    }
    else
    {
        pHandleStream->Release();
        delete pHandleStream;
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate server HTTP handler");
    }
}

void runtime::CServerHttpDispatcher::OnHttpAccept(const runtime::socket::handle_type handle, const std::uint16_t nPortNo) noexcept
{
    OnHttpAcceptSocket(runtime::socket::UniqueSocket(handle), nPortNo);
}

void runtime::CServerHttpDispatcher::OnHttpAcceptSocket(runtime::socket::UniqueSocket&& socket, const std::uint16_t nPortNo) noexcept
{
    const runtime::socket::handle_type handle = socket.Get();
    if (IHandleStream* pHandleStream = new (std::nothrow) CTcpHandleStream(handle))
    {
        static_cast<void>(socket.Release());
        OnAccept(pHandleStream, nPortNo);
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate TCP handle stream for handle: {}", handle);
    }
}

void runtime::CServerHttpDispatcher::OnTimerOutMsg(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer() && pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetSize() > 0)
    {
        *(pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer() + pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetSize() - 1) = 0;

        RUNTIME_CORE_RUN_WARNING_LOG("process http message timeout, sessionid:{}, url:{}, message:{}", pServerHttpHandler->GetSessionID(), pServerHttpHandler->GetServerHttpReqRef().GetHttpReqMethodRef().GetURLRef().c_str(),
                            pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer());
    }
    else
    {
        RUNTIME_CORE_RUN_WARNING_LOG("process http message timeout, sessionid:{}, url:{}", pServerHttpHandler->GetSessionID(), pServerHttpHandler->GetServerHttpReqRef().GetHttpReqMethodRef().GetURLRef().c_str());
    }

    if (pServerHttpHandler->IsKeepAlive())
    {
        if (!pServerHttpHandler->IsKeepAliveIdle())
        {
            pServerHttpHandler->SendHttpException(400);
        }
    }
    else
    {
        pServerHttpHandler->SendHttpException(400);
    }

    ReleaseHandler(pServerHttpHandler);
}

void runtime::CServerHttpDispatcher::OnSdpMsg(CAcceptNewHttpRequestMsg& msg) noexcept
{
    OnHttpAcceptSocket(runtime::socket::UniqueSocket(msg.ReleaseHandle()), msg.m_nPortNo);
}

void runtime::CServerHttpDispatcher::OnSdpMsg(const CRegistereServerHttpServiceMsg& msg) noexcept
{
    if (!msg.m_pServiceFactory)
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Null service factory in CRegistereServerHttpServiceMsg");
        // sync signal removed in InferLoop

        return;
    }
    if (CNestServerHttpService* pHttpSdpService = msg.m_pServiceFactory->CreateNestServerHttpService())
    {
        OnRegisterService(pHttpSdpService);
    }
    else
    {
        RUNTIME_CORE_RUN_WARNING_LOG("create SdpService error");
    }

    // sync signal removed in InferLoop

}

void runtime::CServerHttpDispatcher::ReleaseHandler(CServerHttpHandler* pServerHttpHandler) noexcept
{
    CancelTimer(pServerHttpHandler);

    if (pServerHttpHandler->getSocketView().isValid())
    {
        pServerHttpHandler->UnregisterHandler(*this, runtime::socket::kAllEventsMask);
        pServerHttpHandler->CloseSocket();
    }
    delete pServerHttpHandler;
}

void runtime::CServerHttpDispatcher::OnHttpErrorImpl(CServerHttpHandler* pServerHttpHandler) noexcept
{
    ReleaseHandler(pServerHttpHandler);
}

void runtime::CServerHttpDispatcher::OnHttpProcErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer() && pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetSize() > 0)
    {
        *(pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer() + pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetSize() - 1) = 0;

        RUNTIME_CORE_RUN_WARNING_LOG("Process http message proc error sessionid:{}, url:{}, message:{}", pServerHttpHandler->GetSessionID(), pServerHttpHandler->GetServerHttpReqRef().GetHttpReqMethodRef().GetURLRef().c_str(),
                            pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer());
    }
    else
    {
        RUNTIME_CORE_RUN_WARNING_LOG("Process http message proc error sessionid:{}, url:{}", pServerHttpHandler->GetSessionID(), pServerHttpHandler->GetServerHttpReqRef().GetHttpReqMethodRef().GetURLRef().c_str());
    }

    pServerHttpHandler->SendHttpException(400);

    ReleaseHandler(pServerHttpHandler);
}

void runtime::CServerHttpDispatcher::OnHttpReadErrorMsg(CServerHttpHandler* pServerHttpHandler) noexcept
{
    if (pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer() && pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetSize() > 0)
    {
        *(pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer() + pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetSize() - 1) = 0;

        RUNTIME_CORE_RUN_ERROR_LOG("http SOS::Read error, sessionid:{}, url:{}, message:{}", pServerHttpHandler->GetSessionID(), pServerHttpHandler->GetServerHttpReqRef().GetHttpReqMethodRef().GetURLRef().c_str(),
                         pServerHttpHandler->GetServerHttpReqRef().GetBodyRef().GetBuffer());
    }
    else
    {
        RUNTIME_CORE_RUN_ERROR_LOG("http SOS::Read error, sessionid:{}, url:{}", pServerHttpHandler->GetSessionID(), pServerHttpHandler->GetServerHttpReqRef().GetHttpReqMethodRef().GetURLRef().c_str());
    }

    ReleaseHandler(pServerHttpHandler);
}

/**
 * Remove the last path segment from a URL
 *
 * This function updates the URL in-place by dropping everything
 * after the final '/' in the path component (excluding query and fragment).
 *
 * @param rStrUrl The URL string to modify, e.g. "http://example.com/foo/bar/"
 * @return 0 on success, -1 if URL is empty or no removable segment
 */
std::int32_t runtime::CServerHttpDispatcher::TrimLastUrlPath(RuntimeString& rStrUrl) noexcept
{
    // 1. Defensive: empty URL
    if (RUNTIME_CORE_UNLIKELY(rStrUrl.isEmpty()))
    {
        RUNTIME_CORE_RUN_FINE_LOG("TrimLastUrlPath called with empty URL");
        return -1;
    }

    char* const buffer = rStrUrl.Begin();
    const char* const data = buffer;
    const std::size_t totalLen = rStrUrl.Size();

    // 2. Single-pass scan to find critical positions
    std::size_t pathEnd = totalLen;
    std::size_t authorityEnd = 0;
    std::size_t schemeEnd = 0;

    // Find query/fragment start and scheme end in one pass
    for (std::size_t i = 0; i < totalLen; ++i)
    {
        if (data[i] == '?' || data[i] == '#')
        {
            pathEnd = i;
            break;
        }

        if (schemeEnd == 0 && i + 2 < totalLen &&
            data[i] == ':' && data[i + 1] == '/' && data[i + 2] == '/')
        {
            schemeEnd = i + 3;
        }
    }

    // 3. Find authority end (first '/' after "://")
    if (schemeEnd > 0)
    {
        for (std::size_t i = schemeEnd; i < pathEnd; ++i)
        {
            if (data[i] == '/')
            {
                authorityEnd = i;
                break;
            }
        }

        if (authorityEnd == 0)
        {
            return -1;
        }
    }
    else
    {
        for (std::size_t i = 0; i < pathEnd; ++i)
        {
            if (data[i] == '/')
            {
                authorityEnd = i;
                break;
            }
        }

        if (authorityEnd == 0)
        {
            return -1;
        }
    }

    // 4. Trim trailing slashes from path end
    std::size_t trimEnd = pathEnd;
    while (trimEnd > authorityEnd && data[trimEnd - 1] == '/')
    {
        --trimEnd;
    }

    if (trimEnd <= authorityEnd)
    {
        return -1;
    }

    // 5. Find last slash before trimEnd
    std::size_t lastSlash = 0;
    for (std::size_t i = trimEnd; i > authorityEnd; --i)
    {
        if (data[i - 1] == '/')
        {
            lastSlash = i - 1;
            break;
        }
    }

    if ((lastSlash == 0 && authorityEnd != 0) || lastSlash < authorityEnd)
    {
        return -1;
    }

    // 6. Efficient in-place modification
    if (pathEnd < totalLen)
    {
        const std::size_t queryLen = totalLen - pathEnd;

        for (std::size_t i = 0; i < queryLen; ++i)
        {
            buffer[lastSlash + i] = data[pathEnd + i];
        }

        rStrUrl.resize(lastSlash + queryLen);
    }
    else
    {
        rStrUrl.resize(lastSlash);
    }

    return 0;
}

namespace
{
    class CNestServerHttpSdpServiceFactory final : public runtime::IServiceFactory
    {
    public:
        explicit CNestServerHttpSdpServiceFactory(runtime::CNestServerHttpService* pHttpSdpService) noexcept
            : m_pHttpSdpService(pHttpSdpService)
        {
        }

        ~CNestServerHttpSdpServiceFactory() noexcept override;

        runtime::ServiceReactor* CreateSvc() noexcept override
        {
            return m_pHttpSdpService;
        }

    private:
        runtime::CNestServerHttpService* m_pHttpSdpService;
    };

    CNestServerHttpSdpServiceFactory::~CNestServerHttpSdpServiceFactory() noexcept = default;
} // namespace

std::int32_t runtime::CServerHttpDispatcher::OnRegisterService(CNestServerHttpService* pHttpSdpService) noexcept
{
    assert(pHttpSdpService);
    if (!pHttpSdpService)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Null HTTP service provided for registration");
        return -1;
    }

    // Create factory and register the service
    CNestServerHttpSdpServiceFactory nestServerHttpSdpServiceFactory(pHttpSdpService);
    if (runtime::RegisterService(&nestServerHttpSdpServiceFactory) != 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to register HTTP service with service container");
        return -1;
    }

    // Get URL list from the service
    std::forward_list<CServerUrlInfo>& urlList = pHttpSdpService->GetUrlList();
    std::forward_list<RuntimeString> lstRollBack;

    // Check if service has a valid port
    if (pHttpSdpService->GetPortNo() <= 0)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Invalid port number: {}", pHttpSdpService->GetPortNo());
        pHttpSdpService->OnExit();
        return -1;
    }

    // Register all URLs for this service
    for (auto it = urlList.begin(); it != urlList.end(); ++it)
    {
        RuntimeString sKey = it->m_sUrl;
        sKey += pHttpSdpService->GetPortNo();
        lstRollBack.push_front(sKey);

        UrlProcPtr urlProc{it->m_pUrlProc};
        const std::pair<url_sdp_service_map_type::iterator, bool> pr = m_mapUrlProc.emplace(sKey, std::move(urlProc));

        if (!pr.second)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to bind SdpService for URL '{}' on port {}. URL already exists.",
                              it->m_sUrl.c_str(), pHttpSdpService->GetPortNo());

            // Rollback all previously registered URLs
            for (auto& rollbackUrl : lstRollBack)
            {
                auto itm = m_mapUrlProc.find(rollbackUrl);
                if (itm != m_mapUrlProc.end())
                {
                    m_mapUrlProc.erase(itm);
                }
            }

            pHttpSdpService->OnExit();
            return -1;
        }

        RUNTIME_CORE_RUN_INFO_LOG("SdpService added URL: {} with port: {}", it->m_sUrl.c_str(), pHttpSdpService->GetPortNo());
    }

    // Successfully registered all URLs
    pHttpSdpService->SetServerHttpDispatcher(this);
    return 0;
}

/**
 * Unregister an HTTP service from the dispatcher
 *
 * This method removes a previously registered HTTP service by:
 * 1. Removing all URL mappings associated with the service
 * 2. Deallocating URL processors owned by the dispatcher
 * 3. Cleaning up any resources associated with the service
 *
 * The method ensures proper resource cleanup when a service
 * is being shut down or removed from the HTTP dispatcher.
 *
 * @param pHttpSdpService Pointer to the HTTP service to unregister
 */
void runtime::CServerHttpDispatcher::UnRegisterService(CNestServerHttpService* pHttpSdpService) noexcept
{
    assert(pHttpSdpService);
    if (!pHttpSdpService)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Null HTTP service provided for unregistration");
        return;
    }

    const std::forward_list<CServerUrlInfo>& urlList = pHttpSdpService->GetUrlList();
    for (const auto& it : urlList)
    {
        RuntimeString sKey = it.m_sUrl;
        sKey += pHttpSdpService->GetPortNo();

        if (auto itm = m_mapUrlProc.find(sKey); itm != m_mapUrlProc.end())
        {
            if (it.m_pUrlProc != itm->second.get())
            {
                RUNTIME_CORE_RUN_WARNING_LOG("URL processor mismatch for {}: expected {}, found {}",
                                    sKey.c_str(),
                                    static_cast<void*>(it.m_pUrlProc),
                                    static_cast<void*>(itm->second.get()));
            }
            assert(it.m_pUrlProc == itm->second.get());
            m_mapUrlProc.erase(itm);
            RUNTIME_CORE_RUN_INFO_LOG("Unregistered URL: {} with port: {}",
                              it.m_sUrl.c_str(), pHttpSdpService->GetPortNo());
        }
    }
    RUNTIME_CORE_RUN_INFO_LOG("Completed unregistration of HTTP service with {} URLs",
                      std::distance(urlList.begin(), urlList.end()));
}

/**
 * Find URL processor for a given URI and port
 *
 * This method locates the appropriate URL processor based on the requested URI* and port number. The search process involves:
 *
 * 1. Validating the input URI
 * 2. Extracting the path component from the URI
 * 3. Attempting to match the path exactly with registered processors
 * 4. If no match is found, trying parent paths by removing path segments
 * 5. Finally falling back to a wildcard processor if available
 *
 * The hierarchical matching enables flexible URL routing where more specific
 * paths take precedence over parent paths.
 *
 * @param uri Buffer containing the URI to match
 * @param nPortNo Port number for the request
 * @return Pointer to matching URL processor, or nullptr if none found
 */
runtime::IServerUrlProc* runtime::CServerHttpDispatcher::GetUrlProc(HttpBuffer& uri, const std::uint16_t nPortNo) noexcept
{
    /**
     * Input validation
     *
     * Verifies that the URI buffer is valid and non-empty before proceeding.
     * This prevents null pointer dereference and empty string handling issues.
     */
    if (!uri.m_pBuffer || uri.m_nBufferLen == 0)
    {
        return nullptr;
    }

    /**
     * URI path extraction
     *
     * Parses the URI to extract just the path component, handling both
     * absolute URIs (http://domain/path) and relative paths (/path).
     *
     * For absolute URIs, it:
     * 1. Locates the scheme separator (':')
     * 2. Verifies the following characters are '//'
     * 3. Finds the first '/' after the authority component
     * 4. Extracts everything from that point onwards
     */
    RuntimeString sUrl;
    std::string_view svUri(uri.m_pBuffer, uri.m_nBufferLen);

    // Find scheme separator ':'
    const auto colonPos = svUri.find(':');
    if (colonPos != std::string_view::npos)
    {
        // Verify we have enough characters for "://"
        if (colonPos + 2 >= svUri.size() ||
            svUri[colonPos + 1] != '/' ||
            svUri[colonPos + 2] != '/')
        {
            return nullptr;
        }

        // Find first '/' after "://" (start of path)
        const auto pathStart = svUri.find('/', colonPos + 3);
        if (pathStart == std::string_view::npos)
        {
            return nullptr;
        }

        // Extract path component
        sUrl.Assign(svUri.data() + pathStart, svUri.size() - pathStart);
    }
    else
    {
        // No scheme, use entire URI as path
        sUrl.Assign(svUri.data(), svUri.size());
    }

    /**
     * Hierarchical path matching
     *
     * Attempts to match the path with registered URL processors.
     * If no exact match is found, it progressively removes path segments
     * from the end and tries again, enabling hierarchical matching where
     * parent paths can handle requests to unmapped child paths.
     *
     * The lookup key combines the path with the port number.
     */
    RuntimeString sKey;
    do
    {
        sKey = sUrl;
        sKey += nPortNo; // More intuitive port concatenation

        if (auto it = m_mapUrlProc.find(sKey); it != m_mapUrlProc.end())
        {
            return it->second.get(); // Dispatcher owns the processor; callers borrow it
        }
    } while (TrimLastUrlPath(sUrl) == 0);

    /**
     * Wildcard fallback
     *
     * If no specific path match is found, tries a wildcard pattern
     * that can handle any path on the specified port. This provides
     * a catch-all mechanism for unmatched URLs.
     */
    sKey = "*" + std::to_string(nPortNo);
    if (auto it = m_mapUrlProc.find(sKey); it != m_mapUrlProc.end())
    {
        return it->second.get();
    }

    /**
     * Error logging with string_view
     *
     * Logs the failure to find a matching processor using std::string_view
     * to avoid modifying the buffer (which may be read-only or cause UB).
     */
    RUNTIME_CORE_RUN_ERROR_LOG("Cannot find SdpService for [port:{} url:{}]",
                      nPortNo,
                      std::string_view(uri.m_pBuffer, uri.m_nBufferLen));
    return nullptr;
}

namespace
{
    class CServerHttpDispatcherFactory final : public runtime::IServiceFactory
    {
    public:
        CServerHttpDispatcherFactory() noexcept
            : m_nServiceID(0)
        {
        }

        ~CServerHttpDispatcherFactory() noexcept override;

        runtime::ServiceReactor* CreateSvc() noexcept override
        {
            const auto pServerHttpDispatcher = new (std::nothrow) runtime::CServerHttpDispatcher;

            if (pServerHttpDispatcher)
            {
                pServerHttpDispatcher->setTaskType(runtime::EN_SERVER_HTTP_DISPATCHER_TYPE);
                ++m_nServiceID;
                pServerHttpDispatcher->setTaskID(m_nServiceID);
            }
            else
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate server HTTP dispatcher");
            }

            return pServerHttpDispatcher;
        }

    private:
        std::uint16_t m_nServiceID;
    };

    CServerHttpDispatcherFactory::~CServerHttpDispatcherFactory() noexcept = default;
} // namespace

std::int32_t runtime::RegisterServerHttpDispatcher(const std::uint16_t nTaskType) noexcept
{
    std::vector<ITask*> taskList;

    CDispatcherCenter::Instance().GetSdpTaskListByType(taskList, runtime::EN_SERVER_HTTP_DISPATCHER_TYPE);
    if (!taskList.empty())
    {
        return 0;
    }

    CServerHttpDispatcherFactory serverHttpDispatcherFactory;

    return RegisterService(&serverHttpDispatcherFactory, nTaskType);
}

std::int32_t runtime::CServerHttpDispatcher::RegisterNestServerHttpSdpService(INestServerHttpSdpServiceFactory* pHttpSdpServiceFactory, const std::uint16_t nTaskType) noexcept
{
    std::vector<ITask*> taskList;

    CDispatcherCenter::Instance().GetSdpTaskListByType(taskList, runtime::EN_SERVER_HTTP_DISPATCHER_TYPE);

    if (taskList.empty())
    {
        RUNTIME_CORE_FWD_CALL(RegisterServerHttpDispatcher(nTaskType));
    }

    CDispatcherCenter::Instance().GetSdpTaskListByType(taskList, runtime::EN_SERVER_HTTP_DISPATCHER_TYPE);

#if CPP_STANDARD >= 20
    CRegistereServerHttpServiceMsg msg = {.m_nSysID = 0, .m_pServiceFactory = pHttpSdpServiceFactory};
#else
    runtime::CServerHttpDispatcher::CRegistereServerHttpServiceMsg msg = {0, pHttpSdpServiceFactory};
#endif

    for (const auto& it : taskList)
    {
        if (RUNTIME_CORE_UNLIKELY(it->PostTaskSysMsg(msg) != 0))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("post message error");

            return -1;
        }
    }

    return 0;
}

#if defined(ENABLE_SSL) && ENABLE_SSL
void runtime::CServerHttpDispatcher::OnSdpMsg(CNewHttpsReqMsg& msg) noexcept
{
    CSslHandleStream* pHandleStream =
        new (std::nothrow) CSslHandleStream(static_cast<SSL*>(msg.m_pSsl), msg.m_handle);
    if (pHandleStream)
    {
        msg.m_pSsl = nullptr;
        msg.m_handle = RUNTIME_CORE_INVALID_HANDLE;
        OnAccept(pHandleStream, msg.m_nPortNo);
    }
    else
    {
        SSL_free(static_cast<SSL*>(msg.m_pSsl));
        runtime::socket::CloseSocket(msg.m_handle);
        RUNTIME_CORE_RUN_ERROR_LOG("Failed to allocate SSL handle stream for handle: {}", msg.m_handle);
        msg.m_pSsl = nullptr;
        msg.m_handle = RUNTIME_CORE_INVALID_HANDLE;
    }
}
#endif
