// MyHeaderModule.cpp
// Minimal IIS native (request-level) module: adds "X-MyHeader: Hello" to every response.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <httpserv.h>
#include <new>

namespace
{
    constexpr char   kHeaderName[]  = "X-MyHeader";
    constexpr char   kHeaderValue[] = "Hello";
    constexpr USHORT kHeaderValueLen = sizeof(kHeaderValue) - 1;
}

// One instance per request (created by the factory below).
class CMyHeaderModule : public CHttpModule
{
public:
    REQUEST_NOTIFICATION_STATUS OnBeginRequest(
        IN IHttpContext*        pHttpContext,
        IN IHttpEventProvider*  /*pProvider*/) override
    {
        IHttpResponse* pResponse = pHttpContext->GetResponse();
        if (pResponse != nullptr)
        {
            // fReplace = TRUE: overwrite any existing value instead of appending.
            HRESULT hr = pResponse->SetHeader(kHeaderName, kHeaderValue, kHeaderValueLen, TRUE);
            if (FAILED(hr))
            {
                pResponse->SetStatus(500, "Server Error", 0, hr);
                return RQ_NOTIFICATION_FINISH_REQUEST;
            }
        }
        return RQ_NOTIFICATION_CONTINUE;
    }
};

// IIS asks the factory for a new module instance for each request.
class CMyHeaderModuleFactory : public IHttpModuleFactory
{
public:
    HRESULT GetHttpModule(
        OUT CHttpModule**     ppModule,
        IN  IModuleAllocator* /*pAllocator*/) override
    {
        if (ppModule == nullptr)
            return HRESULT_FROM_WIN32(ERROR_INVALID_PARAMETER);

        // CHttpModule::Dispose() does "delete this" when the request ends.
        CMyHeaderModule* pModule = new (std::nothrow) CMyHeaderModule();
        if (pModule == nullptr)
            return HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_MEMORY);

        *ppModule = pModule;
        return S_OK;
    }

    void Terminate() override
    {
        delete this;
    }
};

// Entry point IIS calls when it loads the DLL (exported via MyHeaderModule.def).
HRESULT __stdcall RegisterModule(
    DWORD                        /*dwServerVersion*/,
    IHttpModuleRegistrationInfo* pModuleInfo,
    IHttpServer*                 /*pGlobalInfo*/)
{
    CMyHeaderModuleFactory* pFactory = new (std::nothrow) CMyHeaderModuleFactory();
    if (pFactory == nullptr)
        return HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_MEMORY);

    HRESULT hr = pModuleInfo->SetRequestNotifications(pFactory, RQ_BEGIN_REQUEST, 0);
    if (FAILED(hr))
        delete pFactory;
    return hr;
}
