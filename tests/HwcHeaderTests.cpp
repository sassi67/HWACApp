// HwcHeaderTests.cpp
// Integration tests for MyHeaderModule: Hostable Web Core runs inside this test process,
// loads MyHeaderModule.dll (path baked into the generated applicationHost.config),
// and each test sends a real HTTP request with WinHTTP.
//
// To debug the module: start this executable under the debugger and set a
// breakpoint in CMyHeaderModule::OnBeginRequest. It runs on an HWC worker thread in this process.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <hwebcore.h>
#include <winhttp.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <optional>
#include <string>

namespace
{
    constexpr wchar_t kHost[] = L"localhost";
    constexpr INTERNET_PORT kPort = 8085;   // must match the binding in applicationHost.config.in

    std::filesystem::path ExeDir()
    {
        wchar_t buf[MAX_PATH];
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(buf).parent_path();
    }

    // hwebcore.h declares PFN_WEB_CORE_ACTIVATE / PFN_WEB_CORE_SHUTDOWN without a calling
    // convention, i.e. __cdecl, but hwebcore.dll exports them as __stdcall (WebCoreActivate
    // ends with "ret 0Ch"). Harmless on x64 (one convention); on x86 it corrupts the stack.
    // So declare our own pointer types with WINAPI (= __stdcall).
    using WebCoreActivateFn = HRESULT (WINAPI*)(PCWSTR appHostConfig, PCWSTR rootWebConfig, PCWSTR instanceName);
    using WebCoreShutdownFn = HRESULT (WINAPI*)(DWORD fImmediate);

    // ---------------------------------------------------------------------------------------
    // Global environment: HWC can be activated only once per process, so start it once
    // before all tests and stop it after the last one.
    // ---------------------------------------------------------------------------------------
    class HwcEnvironment : public ::testing::Environment
    {
    public:
        static inline HRESULT activateResult = E_PENDING;

        void SetUp() override
        {
            wchar_t dllPath[MAX_PATH];
            ExpandEnvironmentStringsW(L"%windir%\\system32\\inetsrv\\" WEB_CORE_DLL_NAME, dllPath, MAX_PATH);

            m_hwc = LoadLibraryW(dllPath);
            if (m_hwc == nullptr)
            {
                activateResult = HRESULT_FROM_WIN32(GetLastError());
                return;
            }

            auto activate = reinterpret_cast<WebCoreActivateFn>(GetProcAddress(m_hwc, WEB_CORE_ACTIVATE_DLL_ENTRY));
            m_shutdown    = reinterpret_cast<WebCoreShutdownFn>(GetProcAddress(m_hwc, WEB_CORE_SHUTDOWN_DLL_ENTRY));
            if (activate == nullptr || m_shutdown == nullptr)
            {
                activateResult = HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
                return;
            }

            const auto dir     = ExeDir();
            const auto appHost = (dir / L"applicationHost.config").wstring();
            const auto rootWeb = (dir / L"root.web.config").wstring();

            activateResult = activate(appHost.c_str(), rootWeb.c_str(), L"MyHeaderModuleTests");
        }

        void TearDown() override
        {
            if (SUCCEEDED(activateResult) && m_shutdown != nullptr)
                m_shutdown(FALSE);   // FALSE = let in-flight requests finish
            if (m_hwc != nullptr)
                FreeLibrary(m_hwc);
        }

    private:
        HMODULE               m_hwc      = nullptr;
        WebCoreShutdownFn     m_shutdown = nullptr;
    };

    // ---------------------------------------------------------------------------------------
    // Minimal WinHTTP client.
    // ---------------------------------------------------------------------------------------
    struct HttpResult
    {
        DWORD                       status = 0;
        std::optional<std::wstring> myHeader;
        std::string                 rawHeaders;
        std::string                 body;
    };

    class WinHttpHandle
    {
    public:
        explicit WinHttpHandle(HINTERNET h = nullptr) : m_h(h) {}
        ~WinHttpHandle() { if (m_h) WinHttpCloseHandle(m_h); }
        WinHttpHandle(const WinHttpHandle&) = delete;
        WinHttpHandle& operator=(const WinHttpHandle&) = delete;
        HINTERNET get() const { return m_h; }
        explicit operator bool() const { return m_h != nullptr; }
    private:
        HINTERNET m_h;
    };

    ::testing::AssertionResult HttpGet(const wchar_t* path, HttpResult& out)
    {
        WinHttpHandle session(WinHttpOpen(L"MyHeaderModuleTests/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        if (!session) return ::testing::AssertionFailure() << "WinHttpOpen failed: " << GetLastError();

        // Generous timeouts so the request survives while you sit on a breakpoint in the module.
        const int kTimeoutMs = IsDebuggerPresent() ? 10 * 60 * 1000 : 30 * 1000;
        WinHttpSetTimeouts(session.get(), kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);

        WinHttpHandle connect(WinHttpConnect(session.get(), kHost, kPort, 0));
        if (!connect) return ::testing::AssertionFailure() << "WinHttpConnect failed: " << GetLastError();

        WinHttpHandle request(WinHttpOpenRequest(connect.get(), L"GET", path, nullptr,
                                                 WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0));
        if (!request) return ::testing::AssertionFailure() << "WinHttpOpenRequest failed: " << GetLastError();

        if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.get(), nullptr))
        {
            return ::testing::AssertionFailure() << "HTTP request failed, WinHTTP error " << GetLastError();
        }

        DWORD size = sizeof(out.status);
        WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &out.status, &size, WINHTTP_NO_HEADER_INDEX);

        wchar_t value[256];
        size = sizeof(value);
        if (WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CUSTOM, L"X-MyHeader", value, &size, WINHTTP_NO_HEADER_INDEX))
            out.myHeader = std::wstring(value, size / sizeof(wchar_t));

        // Raw status line + headers, for failure messages.
        size = 0;
        WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                            WINHTTP_NO_OUTPUT_BUFFER, &size, WINHTTP_NO_HEADER_INDEX);
        if (size > 0)
        {
            std::wstring raw(size / sizeof(wchar_t), L'\0');
            if (WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                                    raw.data(), &size, WINHTTP_NO_HEADER_INDEX))
            {
                raw.resize(size / sizeof(wchar_t));
                for (wchar_t c : raw)
                    out.rawHeaders.push_back(static_cast<char>(c));
            }
        }

        // Body (IIS error pages explain the sub-status, handy when a test fails).
        DWORD available = 0;
        while (WinHttpQueryDataAvailable(request.get(), &available) && available > 0)
        {
            std::string chunk(available, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(request.get(), chunk.data(), available, &read) || read == 0)
                break;
            out.body.append(chunk.data(), read);
        }

        return ::testing::AssertionSuccess();
    }

    std::string Narrow(const std::wstring& w)   // ASCII only: enough for comparing header values
    {
        std::string s;
        s.reserve(w.size());
        for (wchar_t c : w)
            s.push_back(static_cast<char>(c));
        return s;
    }
}

// -------------------------------------------------------------------------------------------
// Tests
// -------------------------------------------------------------------------------------------
class MyHeaderModuleTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE(SUCCEEDED(HwcEnvironment::activateResult))
            << "Hostable Web Core failed to start, HRESULT 0x" << std::hex << HwcEnvironment::activateResult
            << ".\nCheck that the IIS Hostable Web Core feature is enabled and that port "
            << std::dec << kPort << " is free, look in Event Viewer > Application for config errors, and for 0x80070005 (access denied) see README.md: only loopback bindings above port 1024 work without elevation.";
    }
};

TEST_F(MyHeaderModuleTest, AddsHeaderToDefaultDocument)
{
    HttpResult r;
    ASSERT_TRUE(HttpGet(L"/", r));
    EXPECT_EQ(r.status, 200u) << r.rawHeaders << r.body;
    ASSERT_TRUE(r.myHeader.has_value()) << "X-MyHeader missing from response";
    EXPECT_EQ(Narrow(*r.myHeader), "Hello");
}

TEST_F(MyHeaderModuleTest, AddsHeaderToExplicitFile)
{
    HttpResult r;
    ASSERT_TRUE(HttpGet(L"/index.html", r));
    EXPECT_EQ(r.status, 200u) << r.rawHeaders << r.body;
    ASSERT_TRUE(r.myHeader.has_value()) << "X-MyHeader missing from response";
    EXPECT_EQ(Narrow(*r.myHeader), "Hello");
}

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    // Registered after InitGoogleTest: --gtest_list_tests (used by test discovery) returns
    // before environments are set up, so listing tests never starts HWC.
    ::testing::AddGlobalTestEnvironment(new HwcEnvironment());   // gtest takes ownership
    return RUN_ALL_TESTS();
}
