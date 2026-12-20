add_library(MyHeaderModule SHARED
    MyHeaderModule.cpp
    MyHeaderModule.def
)

target_compile_definitions(MyHeaderModule PRIVATE UNICODE _UNICODE)
target_compile_options(MyHeaderModule PRIVATE /W4 /permissive-)
# Static CRT for the module only: no VC++ redist needed on the server.
# (The tests use the default dynamic CRT to match vcpkg's GoogleTest.)
set_property(TARGET MyHeaderModule PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
