# HWACApp
POC to develop integration tests for an IIS native module, using the Hosted Web Core (HWC) features through Google Test.

The module is a request-level IIS module (`CHttpModule`) that overrides only `OnBeginRequest` and adds the header `X-MyHeader: Hello` to responses. The test executable hosts the IIS engine in its own process, loads the module, and checks the header with real HTTP requests. Because everything runs in one process, you can debug the module directly from the tests.

## Layout

| Path | Content |
| --- | --- |
| `module/` | The IIS native module (`MyHeaderModule.dll`) |
| `tests/` | Google Test executable, HWC configuration template and test web content |
| `CMakePresets.json` | Visual Studio 2026 x64 presets |

## Prerequisites

- **Windows 10/11 or Windows Server**, 64-bit.
- **Visual Studio 2026** with the *Desktop development with C++* workload and a Windows SDK (it provides `httpserv.h` and `hwebcore.h`).
- **CMake 4.2 or later**, the first version with the Visual Studio 2026 generator.
- **[vcpkg](https://github.com/microsoft/vcpkg)**, with the `VCPKG_ROOT` environment variable set to its folder, and GoogleTest installed:

  ```powershell
  & "$env:VCPKG_ROOT\vcpkg.exe" install gtest:x64-windows
  ```

- **IIS Hostable Web Core** and the IIS features used by the test configuration. Run this from an elevated PowerShell:

  ```powershell
  Enable-WindowsOptionalFeature -Online -All -FeatureName IIS-HostableWebCore, IIS-StaticContent, IIS-DefaultDocument, IIS-HttpErrors
  ```

- **TCP port 8085** free on the local machine.

## Build and test

Run from the repository root:

```powershell
cmake --preset vs2026-x64
cmake --build --preset debug
ctest --preset debug
```

The tests do not need elevation as delivered, because they bind only to `localhost:8085`. See [Do the tests need administrator rights?](#do-the-tests-need-administrator-rights) before you change the binding.

Use `cmake --build --preset release` to build the Release DLL, `build\module\Release\MyHeaderModule.dll`.

## Do the tests need administrator rights?

Not with the default binding. HWC registers the site's URL with HTTP.sys, the Windows HTTP listener, and the binding decides whether that needs elevation. A process without elevation can register a URL only if it is limited to this machine (loopback) **and** its port is above 1024.

These bindings (`bindingInformation` in `tests/applicationHost.config.in`) were tried from a non-elevated prompt on Windows 11:

| Binding | Without elevation |
| --- | --- |
| `*:8085:localhost` (default) | Works |
| `127.0.0.1:<port>:` or `[::1]:<port>:`, port above 1024 | Works |
| `*:<port>:localhost`, port 1024 or lower | Access denied |
| `*:<port>:` (all host names) | Access denied |
| `*:<port>:some.host.name` | Access denied |
| `127.0.0.1:<port>:localhost` (IP address and host name together) | Access denied |

"Access denied" means that `WebCoreActivate` returns `0x80070005`. In that case use one of the working bindings, or run the tests elevated (for Visual Studio, *Run as administrator*; the same applies to a CI agent). HTTP.sys also lets an administrator reserve a URL for a user once, with `netsh http add urlacl`; this has not been tried with this project.

Enabling the Windows features in the prerequisites always needs elevation, but only once.

## Debug the module

1. Open the generated solution in `build\` with Visual Studio.
2. Set a breakpoint in `CMyHeaderModule::OnBeginRequest` (`module/MyHeaderModule.cpp`).
3. Press F5. `HwcHeaderTests` is already the startup project.

When a debugger is attached, the HTTP timeouts of the tests are raised to 10 minutes.

## 32-bit build

There is no preset for it yet, but the module and the tests also work as 32-bit:

```powershell
& "$env:VCPKG_ROOT\vcpkg.exe" install gtest:x86-windows
cmake -S . -B build-x86 -G "Visual Studio 18 2026" -A Win32 -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x86-windows
cmake --build build-x86 --config Debug
ctest --test-dir build-x86 -C Debug --output-on-failure
```

Do not run the x64 and x86 tests at the same time: they use the same port.

## Troubleshooting

- **HTTP 500.19**: the HWC configuration is invalid. The failing test prints the IIS error page, which names the section or file at fault. The template is `tests/applicationHost.config.in`.
- **HWC does not start with `0x80070005`** (access denied): the binding needs administrator rights, see [above](#do-the-tests-need-administrator-rights).
- **HWC does not start with another error**: check that the Windows features above are enabled and that port 8085 is free. To change the port, edit both `tests/applicationHost.config.in` and `kPort` in `tests/HwcHeaderTests.cpp`.

## License

[MIT](LICENSE)
