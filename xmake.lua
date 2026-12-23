set_project("openvlsi")
set_version("0.1.0")
set_languages("c++20")
add_rules("mode.debug", "mode.release")

-- XPack provides `xmake pack` for NSIS installers and archive releases.
includes("@builtin/xpack")

local is_windows = is_plat("windows", "mingw", "msys", "cygwin")
local is_msvc = is_plat("windows")
local is_macos = is_plat("macosx")
local is_linux = is_plat("linux")

local function env_bool(name, default)
    local value = os.getenv(name)
    if value == nil or value == "" then
        return default
    end
    value = value:lower()
    return value ~= "0" and value ~= "false" and value ~= "off" and value ~= "no"
end

-- Project scripts run in a restricted Lua sandbox, so package discovery is
-- done by looking for pkg-config metadata in the standard locations. Set
-- PKG_CONFIG_PATH/MINGW_PREFIX when dependencies live elsewhere.
local function split_path_list(value, separator)
    local result = {}
    if not value or value == "" then
        return result
    end
    for entry in value:gmatch("[^" .. separator .. "]+") do
        if entry ~= "" then
            table.insert(result, entry)
        end
    end
    return result
end

local function append_path_list(dirs, value, defaultSeparator)
    if not value or value == "" then
        return
    end
    local separator = defaultSeparator
    if value:find(";", 1, true) then
        separator = ";"
    elseif is_host("windows") and value:match("^%a:[/\\]") then
        -- A single Windows path such as C:\msys64\ucrt64\lib\pkgconfig.
        table.insert(dirs, value)
        return
    end
    for _, entry in ipairs(split_path_list(value, separator)) do
        table.insert(dirs, entry)
    end
end

local function pkg_search_dirs()
    local dirs = {}
    local separator = is_host("windows") and ";" or ":"
    append_path_list(dirs, os.getenv("OPENVLSI_PKG_CONFIG_DIR"), separator)
    append_path_list(dirs, os.getenv("PKG_CONFIG_PATH"), separator)
    append_path_list(dirs, os.getenv("PKG_CONFIG_LIBDIR"), separator)
    if is_host("windows") then
        local prefix = os.getenv("MINGW_PREFIX") or os.getenv("MSYSTEM_PREFIX")
        if prefix and prefix ~= "" then
            table.insert(dirs, path.join(prefix, "lib", "pkgconfig"))
            table.insert(dirs, path.join(prefix, "share", "pkgconfig"))
        end
        for _, prefix in ipairs({"C:/msys64/ucrt64", "C:/msys64/mingw64", "C:/msys64/clang64"}) do
            table.insert(dirs, path.join(prefix, "lib", "pkgconfig"))
            table.insert(dirs, path.join(prefix, "share", "pkgconfig"))
        end
    elseif is_host("macosx") then
        for _, prefix in ipairs({"/opt/homebrew", "/usr/local"}) do
            table.insert(dirs, path.join(prefix, "lib", "pkgconfig"))
            table.insert(dirs, path.join(prefix, "share", "pkgconfig"))
            table.insert(dirs, path.join(prefix, "opt", "openssl@3", "lib", "pkgconfig"))
        end
    else
        for _, dir in ipairs({
            "/usr/lib/pkgconfig",
            "/usr/lib64/pkgconfig",
            "/usr/lib/x86_64-linux-gnu/pkgconfig",
            "/usr/share/pkgconfig",
            "/usr/local/lib/pkgconfig",
            "/usr/local/share/pkgconfig",
        }) do
            table.insert(dirs, dir)
        end
        for _, dir in ipairs(os.dirs("/usr/lib/*/pkgconfig")) do
            table.insert(dirs, dir)
        end
    end
    return dirs
end

local pkg_dirs = pkg_search_dirs()

local function pkg_available(name)
    for _, dir in ipairs(pkg_dirs) do
        if os.isfile(path.join(dir, name .. ".pc")) then
            return true
        end
    end
    return false
end

local function find_pkg(names)
    for _, name in ipairs(names) do
        if pkg_available(name) then
            return "pkgconfig::" .. name
        end
    end
    return nil
end

local function append_package(list, package)
    if package then
        table.insert(list, package)
    end
end

-- Opt-in toggles. OpenROAD remains Linux-only by default because its helper is
-- built with Bazel and the Bash build script; other platforms still build all
-- other OpenVLSI components. GUI and Python targets are skipped when their SDKs are
-- not available.
option("openvlsi_openroad")
    set_default(env_bool("OPENVLSI_ENABLE_OPENROAD", os.host() == "linux"))
    set_description("Build the OpenROAD physical-design helper")
option_end()

option("openvlsi_gui")
    set_default(env_bool("OPENVLSI_BUILD_GUI", true))
    set_description("Build the Qt 6 desktop application")
option_end()

option("openvlsi_python")
    if os.getenv("OPENVLSI_BUILD_PYTHON") ~= nil and os.getenv("OPENVLSI_BUILD_PYTHON") ~= "" then
        set_default(env_bool("OPENVLSI_BUILD_PYTHON", false))
    else
        set_default("auto")
    end
    set_description("Build the openvlsipy Python bindings (auto when unset)")
option_end()

local function opt_enabled(v)
    return v == true or v == "true"
end
local function opt_disabled(v)
    return v == false or v == "false"
end

local enable_openroad = opt_enabled(get_config("openvlsi_openroad"))
local build_gui = opt_enabled(get_config("openvlsi_gui"))
local gui_explicit = build_gui

-- Bake a small build fingerprint into openvlsilib so MCP clients can detect a
-- long-lived server that was started before the last install.
--
-- The fingerprint must be stable across no-op xmake invocations. Deriving the
-- timestamp from the clock here makes every `xmake run/build` look like a
-- configuration change, invalidating all cached objects. Use the newest
-- first-party source timestamp instead, and fall back to the clock only when
-- no source files are available.
-- Set OPENVLSI_BUILD_COMMIT/OPENVLSI_BUILD_TIME explicitly for reproducible packaging.
local build_commit = os.getenv("OPENVLSI_BUILD_COMMIT")
local build_time = os.getenv("OPENVLSI_BUILD_TIME")
if not build_time then
    local latest_mtime = 0
    local fingerprint_files = {
        "xmake.lua",
        "src/**.cpp",
        "src/**.hpp",
        "include/**.hpp",
    }
    for _, pattern in ipairs(fingerprint_files) do
        for _, file in ipairs(os.files(pattern)) do
            local mtime = os.mtime(file)
            if mtime then
                -- xmake 3.1.3+ returns fractional seconds (mtime + nsec/1e9)
                -- while Lua's os.date rejects non-integer timestamps. Truncate
                -- to whole seconds so configure works on 3.1.2 and 3.1.3+ and
                -- sub-second edits do not change the fingerprint.
                mtime = math.floor(mtime)
                if mtime > latest_mtime then
                    latest_mtime = mtime
                end
            end
        end
    end
    if latest_mtime == 0 then
        latest_mtime = math.floor(os.time())
    end
    build_time = os.date("!%Y-%m-%dT%H:%M:%SZ", math.floor(latest_mtime))
end
local build_type = is_mode("release") and "release" or "debug"

local function define_string(name, value)
    value = tostring(value):gsub("\\", "\\\\"):gsub('"', '\\"')
    return name .. '="' .. value .. '"'
end

local source_define = {define_string("OPENVLSI_SOURCE_DIR", os.projectdir())}
local generated_include_dir = path.join(get_config("builddir") or "build", "generated",
                                        tostring(get_config("plat") or os.host()),
                                        tostring(get_config("arch") or os.arch()), build_type)

-- Agent Client Protocol support. The normal build uses the bundled
-- third_party/agentsdk-cpp submodule. AGENTSDK_CPP_DIR and a sibling checkout
-- remain supported for downstream packaging.
local agentsdk_dir = os.getenv("AGENTSDK_CPP_DIR")
if not agentsdk_dir or not os.isdir(agentsdk_dir) then
    local bundled = path.join(os.projectdir(), "third_party", "agentsdk-cpp")
    if os.isdir(bundled) then
        agentsdk_dir = bundled
    end
end
if not agentsdk_dir or not os.isdir(agentsdk_dir) then
    local sibling = path.join(os.projectdir(), "..", "agentsdk-cpp")
    if os.isdir(sibling) then
        agentsdk_dir = sibling
    end
end
local has_agentsdk = agentsdk_dir and os.isdir(path.join(agentsdk_dir, "src", "agentsdk"))
if has_agentsdk then
    agentsdk_dir = path.absolute(agentsdk_dir)
end

-- Dependencies are resolved through pkg-config on every platform. This keeps
-- Linux, macOS (Homebrew), and Windows (MSYS2 UCRT64) on the same code path.
-- Set PKG_CONFIG_PATH to the prefix that provides the .pc files when the
-- dependency is installed outside the compiler's default search path.
local core_packages = {}
local fallback_includedirs = {}
local fallback_linkdirs = {}
local fallback_links = {}

-- Header-only packages fall back to xmake's package manager when the host
-- does not provide pkg-config metadata. This keeps fresh CI images and local
-- setups buildable without manual header installation.
local spdlog_package = find_pkg({"spdlog"})
if spdlog_package then
    append_package(core_packages, spdlog_package)
else
    table.insert(core_packages, "spdlog")
end
local nlohmann_package = find_pkg({"nlohmann_json"})
if nlohmann_package then
    append_package(core_packages, nlohmann_package)
else
    table.insert(core_packages, "nlohmann_json")
end
local toml_package = find_pkg({"tomlplusplus"})
if toml_package then
    append_package(core_packages, toml_package)
else
    table.insert(core_packages, "toml++")
end

local openssl_package = find_pkg({"openssl"})
append_package(core_packages, openssl_package)
if not openssl_package then
    local prefix = os.getenv("OPENVLSI_OPENSSL_PREFIX")
    if prefix and os.isdir(prefix) then
        table.insert(fallback_includedirs, path.join(prefix, "include"))
        table.insert(fallback_linkdirs, path.join(prefix, "lib"))
    end
    table.insert(fallback_links, "ssl")
    table.insert(fallback_links, "crypto")
end

local zlib_package = find_pkg({"zlib"})
append_package(core_packages, zlib_package)
if not zlib_package then
    table.insert(fallback_links, "z")
end

local ngspice_package = find_pkg({"ngspice", "libngspice"})
append_package(core_packages, ngspice_package)
if not ngspice_package then
    local candidates = {}
    local configured = os.getenv("OPENVLSI_NGSPICE_PREFIX")
    if configured and configured ~= "" then
        table.insert(candidates, configured)
    end
    if is_host("windows") then
        local prefix = os.getenv("MINGW_PREFIX") or os.getenv("MSYSTEM_PREFIX")
        if prefix and prefix ~= "" then
            table.insert(candidates, prefix)
        end
    end
    for _, prefix in ipairs({"/opt/homebrew/opt/libngspice", "/usr/local/opt/libngspice", "/opt/homebrew",
                             "/usr/local"}) do
        table.insert(candidates, prefix)
    end
    for _, prefix in ipairs(candidates) do
        if os.isfile(path.join(prefix, "include", "ngspice", "sharedspice.h")) then
            table.insert(fallback_includedirs, path.join(prefix, "include"))
            table.insert(fallback_linkdirs, path.join(prefix, "lib"))
            table.insert(fallback_links, "ngspice")
            break
        end
    end
end

-- The source-built xmake package is used instead of distro pkg-config
-- metadata, which can point at unusable LTO stubs on some Linux systems.
table.insert(core_packages, "clipper2")

local function apply_fallbacks()
    for _, directory in ipairs(fallback_includedirs) do
        add_includedirs(directory)
    end
    for _, directory in ipairs(fallback_linkdirs) do
        add_linkdirs(directory)
    end
    for _, link in ipairs(fallback_links) do
        add_links(link)
    end
end

local agent_packages = {}
if has_agentsdk then
    local curl_package = find_pkg({"libcurl"})
    append_package(agent_packages, curl_package or "libcurl")
    -- Use the source-built xmake package instead of distro pkg-config metadata.
    -- Linking the installed binaries to a distro shared simdjson can break them
    -- across ABI updates and leaves cached objects built against old headers.
    table.insert(agent_packages, "simdjson")
end

local qt_packages = {}
local qt_framework_dir
local qt_framework_includes = {}
local qt_framework_names = {}
local has_qt = pkg_available("Qt6Widgets") and pkg_available("Qt6Svg") and pkg_available("Qt6SvgWidgets")
local has_ui_test = build_gui and has_qt and pkg_available("Qt6WebSockets") and pkg_available("Qt6Test")
if build_gui and has_qt then
    append_package(qt_packages, find_pkg({"Qt6Widgets"}))
    append_package(qt_packages, find_pkg({"Qt6Svg"}))
    append_package(qt_packages, find_pkg({"Qt6SvgWidgets"}))
    if has_ui_test then
        append_package(qt_packages, find_pkg({"Qt6WebSockets"}))
        append_package(qt_packages, find_pkg({"Qt6Test"}))
    end
elseif build_gui then
    -- The official Qt macOS packages are framework builds without .pc
    -- files. Accept an explicit SDK prefix and link the frameworks directly.
    local prefix = os.getenv("OPENVLSI_QT_PREFIX")
    if prefix and os.isdir(prefix) then
        local framework_dir = path.join(prefix, "lib")
        local modules = {"QtCore", "QtGui", "QtWidgets", "QtSvg", "QtSvgWidgets"}
        local ui_test_frameworks =
            os.isdir(path.join(framework_dir, "QtWebSockets.framework", "Headers")) and
                os.isdir(path.join(framework_dir, "QtTest.framework", "Headers"))
        if ui_test_frameworks then
            table.insert(modules, "QtWebSockets")
            table.insert(modules, "QtTest")
        end
        local complete = true
        local includes = {}
        for _, module in ipairs(modules) do
            local headers = path.join(framework_dir, module .. ".framework", "Headers")
            if os.isdir(headers) then
                table.insert(includes, headers)
            else
                complete = false
            end
        end
        if complete then
            has_qt = true
            qt_framework_dir = framework_dir
            qt_framework_includes = includes
            qt_framework_names = modules
            has_ui_test = ui_test_frameworks
        end
    end
end
if build_gui and not has_qt then
    if gui_explicit then
        raise("gui explicitly enabled but Qt 6 (Widgets, Svg, SvgWidgets) was not found")
    end
    print("warning: Qt 6 (Widgets, Svg, SvgWidgets) was not found; skipping the openvlsi GUI target " ..
              "(install Qt 6 or set OPENVLSI_QT_PREFIX to a Qt SDK; set OPENVLSI_BUILD_GUI=0 or --gui=false to silence)")
    build_gui = false
end

-- Optional Python bindings. Discover Python headers, libpython, and nanobind via filesystem
-- layout (root scope cannot spawn subprocesses); explicit env vars override every guess.
-- OPENVLSI_PYTHON may point at a venv interpreter: its prefix gives <venv>/lib/python3.X/site-packages/nanobind.
local python_exe_env = os.getenv("OPENVLSI_PYTHON")
local python_version = os.getenv("OPENVLSI_PYTHON_VERSION")
local python_include = os.getenv("OPENVLSI_PYTHON_INCLUDE")
local python_libdir = os.getenv("OPENVLSI_PYTHON_LIBDIR")
local python_lib = os.getenv("OPENVLSI_PYTHON_LIB")
local nanobind_root = os.getenv("NANOBIND_ROOT")

local nb_candidates = {}
if nanobind_root and nanobind_root ~= "" then
    table.insert(nb_candidates, nanobind_root)
end
if python_exe_env and python_exe_env ~= "" then
    local venv_bin = path.directory(python_exe_env)
    local venv_root = path.directory(venv_bin)
    for _, d in ipairs(os.dirs(path.join(venv_root, "lib", "python3*", "site-packages", "nanobind")) or {}) do
        table.insert(nb_candidates, d)
        if not python_version then
            python_version = d:match("python(%d+%.%d+)")
        end
    end
end
for _, pattern in ipairs({
    "/usr/lib/python3*/site-packages/nanobind",
    "/usr/local/lib/python3*/site-packages/nanobind",
    "/usr/lib/python3*/dist-packages/nanobind",
    "/usr/local/lib/python3*/dist-packages/nanobind",
    "/usr/lib/python3/dist-packages/nanobind",
    (os.getenv("HOME") or "") .. "/.local/lib/python3*/site-packages/nanobind",
}) do
    for _, d in ipairs(os.dirs(pattern) or {}) do
        table.insert(nb_candidates, d)
    end
end

local function valid_nanobind(dir)
    return dir and dir ~= "" and os.isdir(path.join(dir, "include")) and
               os.isfile(path.join(dir, "src", "nb_combined.cpp"))
end

if not valid_nanobind(nanobind_root) then
    nanobind_root = nil
    for _, cand in ipairs(nb_candidates) do
        if valid_nanobind(cand) then
            if not nanobind_root then
                nanobind_root = cand
            end
            if python_version and cand:find(python_version, 1, true) then
                nanobind_root = cand
                break
            end
        end
    end
end

local py_ver_dirs = {}
for _, d in ipairs(os.dirs("/usr/include/python3.*") or {}) do
    if os.isfile(path.join(d, "Python.h")) then
        table.insert(py_ver_dirs, d)
    end
end
for _, d in ipairs(os.dirs("/usr/local/include/python3.*") or {}) do
    if os.isfile(path.join(d, "Python.h")) then
        table.insert(py_ver_dirs, d)
    end
end

if not python_version and nanobind_root then
    python_version = nanobind_root:match("python(%d+%.%d+)")
end
if not python_version then
    python_version = py_ver_dirs[1] and py_ver_dirs[1]:match("python(%d+%.%d+)")
    for _, d in ipairs(py_ver_dirs) do
        local v = d:match("python(%d+%.%d+)")
        local cur = v:match("%.(%d+)") and tonumber(v:match("%.(%d+)")) or 0
        local best = python_version and tonumber(python_version:match("%.(%d+)")) or 0
        if v and cur > best then
            python_version = v
        end
    end
end
python_version = python_version or "3"

if not python_include or python_include == "" then
    local try_inc = {"/usr/include/python" .. python_version, "/usr/local/include/python" .. python_version}
    if python_exe_env and python_exe_env ~= "" then
        table.insert(try_inc, path.join(path.directory(path.directory(python_exe_env)), "include", "python" .. python_version))
    end
    for _, cand in ipairs(try_inc) do
        if os.isfile(path.join(cand, "Python.h")) then
            python_include = cand
            break
        end
    end
end
python_include = python_include or ("/usr/include/python" .. python_version)

if not python_lib then
    python_lib = is_windows and ("python" .. python_version:gsub("%.", "")) or ("python" .. python_version)
end
if not python_libdir or python_libdir == "" then
    if not is_windows and not is_macos then
        for _, dir in ipairs({"/usr/lib", "/usr/lib/x86_64-linux-gnu", "/usr/local/lib", "/usr/lib64"}) do
            local so_files = os.files(path.join(dir, "libpython" .. python_version .. ".so*")) or {}
            if #so_files > 0 then
                python_libdir = dir
                break
            end
        end
    end
end

local robin_map_inc = path.join(nanobind_root or "", "ext", "robin_map", "include")
local has_python = os.isdir(python_include) and nanobind_root ~= nil and
                       os.isdir(path.join(nanobind_root, "include")) and os.isdir(path.join(nanobind_root, "src")) and
                       os.isfile(path.join(nanobind_root, "src", "nb_combined.cpp"))
local python_option = get_config("openvlsi_python")
local build_python = false
if opt_disabled(python_option) then
    build_python = false
elseif opt_enabled(python_option) then
    if not has_python then
        raise("Python bindings explicitly requested (--python=true / OPENVLSI_BUILD_PYTHON=1) but Python headers or " ..
                  "nanobind sources were not found at '" .. tostring(python_include) .. "' / '" .. tostring(nanobind_root) ..
                  "'. Install python3-dev and nanobind (e.g. python3 -m pip install nanobind) or set NANOBIND_ROOT.")
    end
    build_python = true
else
    build_python = has_python
    if not has_python then
        print("info: Python " .. tostring(python_version) .. " headers or nanobind sources were not found at '" ..
                  tostring(python_include) .. "' / '" .. tostring(nanobind_root) ..
                  "'; skipping the openvlsipy target (install python3-dev + nanobind or pass --python=true to require it)")
    end
end

for _, package in ipairs(core_packages) do
    add_requires(package)
end
for _, package in ipairs(agent_packages) do
    if package == "simdjson" then
        -- Never resolve simdjson to the distro shared library: its ABI changes
        -- across updates and would break installed binaries or cached objects.
        add_requires(package, {system = false})
    else
        add_requires(package)
    end
end
for _, package in ipairs(qt_packages) do
    add_requires(package)
end

-- First-party warnings. Third-party headers are included via system paths, so
-- -Werror is intentionally not enabled.
local first_party_warnings
if is_msvc then
    first_party_warnings = {"/W3", "/utf-8", "/permissive-"}
else
    first_party_warnings = {"-Wall", "-Wextra", "-Wpedantic", "-Wno-missing-field-initializers"}
end

-- MSYS2 UCRT64 GCC can be invoked from outside its shell without resolving the
-- target C headers. Add the sysroot include after the built-in dirs so
-- <cstdlib>'s #include_next <stdlib.h> still finds it.
local toolchain_cxxflags = {}
-- Qt 6.8's qyieldcpu.h calls __yield() on Apple Silicon without including
-- <arm_acle.h>. Xcode 26 diagnoses the implicit declaration as an error, so
-- force the header in before any Qt header is parsed.
if is_macos and is_arch("arm64") then
    table.insert(toolchain_cxxflags, "-include")
    table.insert(toolchain_cxxflags, "arm_acle.h")
end
local mingw_sysroot = os.getenv("OPENVLSI_MINGW_SYSROOT")
if is_windows and mingw_sysroot and mingw_sysroot ~= "" then
    -- MSYS2 installs the C headers directly under <prefix>/include; older
    -- MinGW layouts use <prefix>/x86_64-w64-mingw32/include. Add only the
    -- directory that exists so we do not pass a bogus compiler input path.
    local mingw_include = path.join(mingw_sysroot, "include")
    if not os.isdir(mingw_include) then
        mingw_include = path.join(mingw_sysroot, "x86_64-w64-mingw32", "include")
    end
    if os.isdir(mingw_include) then
        table.insert(toolchain_cxxflags, "-idirafter")
        table.insert(toolchain_cxxflags, mingw_include)
    end
end
local function apply_toolchain_flags()
    if #toolchain_cxxflags > 0 then
        -- The directory is a compiler argument, not a probeable flag, so
        -- force xmake to keep it on the command line.
        add_cxxflags(toolchain_cxxflags, {force = true})
    end
end

-- The C++ OpenROAD helper is required by the physical implementation flow
-- and the ODB-backed previews. It is Linux-only in the default build because
-- its pinned upstream toolchain is built with Bazel and Bash.
if enable_openroad then
    target("openvlsi-openroad")
        set_kind("phony")
        on_build(function (target)
            -- A phony target is never up to date, so this would otherwise re-run the
            -- full OpenROAD Bazel build on every `xmake build/run openvlsi`. Skip it once
            -- the helper is installed; `xmake build -r openvlsi-openroad` still forces a
            -- rebuild.
            if os.isfile(path.join(target:targetdir(), "openvlsi-openroad")) then
                return
            end
            os.execv("bash", {
                path.join(os.projectdir(), "scripts", "build-openvlsi-openroad.sh"),
                "--output-dir", target:targetdir()
            })
        end)
end

target("openvlsilib")
    set_kind("static")
    add_files("src/openvlsilib/*.cpp")
    add_includedirs("include", {public = true})
    add_defines(source_define, {public = true})
    add_includedirs(generated_include_dir, {private = true})
    before_build(function (target)
        local py_bin = os.getenv("OPENVLSI_PYTHON") or (is_windows and "python" or "python3")
        os.execv(py_bin, {path.join(os.projectdir(), "scripts", "gen_build_info_header.py"),
                              path.join(generated_include_dir, "build_info_config.hpp"),
                              tostring(target:version() or "0.1.0"), build_commit or "", build_time, build_type,
                              build_gui and "1" or "0", build_python and "1" or "0", enable_openroad and "1" or "0"})
    end)
    if not is_msvc then
        add_cxxflags("-fPIC", {public = true})
    end
    add_cxxflags(first_party_warnings)
    apply_toolchain_flags()
    apply_fallbacks()
    for _, package in ipairs(core_packages) do
        add_packages(package, {public = true})
    end
    if is_windows then
        add_syslinks("ws2_32", "wsock32", "crypt32", "advapi32", "user32")
    elseif is_linux then
        add_syslinks("dl", "pthread")
    end

if has_agentsdk then
    target("agentsdk")
        set_kind("static")
        set_languages("c++20")
        add_files(path.join(agentsdk_dir, "src", "agentsdk", "**.cpp"))
        -- The A2A HTTP server is POSIX-socket-only and is not used by OpenVLSI.
        -- ACP and MCP remain available on every platform.
        remove_files(path.join(agentsdk_dir, "src", "agentsdk", "a2a", "server.cpp"))
        remove_files(path.join(agentsdk_dir, "src", "agentsdk", "a2a", "http", "http_listener.cpp"))
        remove_files(path.join(agentsdk_dir, "src", "agentsdk", "a2a", "http", "http_server.cpp"))
        remove_files(path.join(agentsdk_dir, "src", "agentsdk", "a2a", "http", "json_rpc_server.cpp"))
        add_includedirs(path.join(agentsdk_dir, "src"), {public = true})
        for _, package in ipairs(agent_packages) do
            add_packages(package, {public = true})
        end
        -- spdlog is public already through openvlsilib for OpenVLSI targets, but the
        -- standalone SDK also needs it when built on its own.
        for _, package in ipairs(core_packages) do
            if package:find("spdlog") then
                add_packages(package, {public = true})
            end
        end
        if not is_msvc then
            add_cxxflags("-fPIC")
        end
        apply_toolchain_flags()
        if is_windows then
            add_syslinks("ws2_32", "wsock32", "crypt32", "advapi32", "user32")
        elseif is_linux then
            add_syslinks("pthread", "dl")
        end
end

if build_gui then
    target("openvlsi")
        set_kind("binary")
        add_files("src/openvlsi/*.cpp")
        if has_ui_test then
            add_defines("OPENVLSI_HAVE_UI_TEST_SERVER=1")
        else
            remove_files("src/openvlsi/ui_test_server.cpp")
        end
        if is_windows then
            add_files("assets/openvlsi.rc")
        end
        add_deps("openvlsilib")
        if enable_openroad then
            add_deps("openvlsi-openroad")
        end
        add_defines(source_define)
        add_cxxflags(first_party_warnings)
        apply_toolchain_flags()
        apply_fallbacks()
        for _, package in ipairs(core_packages) do
            add_packages(package)
        end
        for _, package in ipairs(qt_packages) do
            add_packages(package)
        end
        if qt_framework_dir then
            add_frameworkdirs(qt_framework_dir)
            for _, framework in ipairs(qt_framework_names) do
                add_frameworks(framework)
            end
            for _, include in ipairs(qt_framework_includes) do
                add_includedirs(include)
            end
        end
        add_installfiles("assets/icons/tabs/*.svg", {prefixdir = "share/openvlsi/icons/tabs"})
        if is_linux then
            add_ldflags("-no-pie", {force = true})
            add_rpathdirs("$ORIGIN/../lib")
        elseif is_macos then
            add_rpathdirs("@loader_path/../lib")
        end
        if has_agentsdk then
            add_deps("agentsdk")
            add_defines("OPENVLSI_HAVE_AGENTSDK=1")
            for _, package in ipairs(agent_packages) do
                add_packages(package)
            end
        end
end

target("openvlsi-cli")
    set_kind("binary")
    add_files("src/openvlsi-cli/main.cpp")
    add_deps("openvlsilib")
    if enable_openroad then
        add_deps("openvlsi-openroad")
    end
    add_cxxflags(first_party_warnings)
    add_includedirs("include")
    add_defines(source_define)
    apply_toolchain_flags()
    apply_fallbacks()
    for _, package in ipairs(core_packages) do
        add_packages(package)
    end

target("openvlsi-pkg")
    set_kind("binary")
    add_files("src/openvlsi-pkg/main.cpp")
    add_deps("openvlsilib")
    add_cxxflags(first_party_warnings)
    add_includedirs("include")
    apply_toolchain_flags()
    apply_fallbacks()
    for _, package in ipairs(core_packages) do
        add_packages(package)
    end

target("openvlsi-mcp")
    set_kind("binary")
    add_files("src/openvlsi-mcp/main.cpp")
    add_deps("openvlsilib")
    if enable_openroad then
        add_deps("openvlsi-openroad")
    end
    add_cxxflags(first_party_warnings)
    add_includedirs("include")
    add_defines(source_define)
    apply_toolchain_flags()
    apply_fallbacks()
    for _, package in ipairs(core_packages) do
        add_packages(package)
    end
    if has_agentsdk then
        add_deps("agentsdk")
        add_defines("OPENVLSI_HAVE_AGENTSDK=1")
        for _, package in ipairs(agent_packages) do
            add_packages(package)
        end
    end

-- The doctest suite uses POSIX process and environment APIs. Keep it on
-- Linux/macOS; Windows release builds still compile all application targets.
if not is_windows then
    target("doctest")
        set_kind("binary")
        add_files("tests/*.cpp")
        -- The openvlsi-openroad stage argument parser is pure (types.hpp only),
        -- so its contract tests run in the fast suite without the OpenROAD SDK.
        add_files("openroad_sdk/src/worker_args.cpp")
        add_deps("openvlsilib")
        add_cxxflags(first_party_warnings)
        add_includedirs("include", "openroad_sdk/include")
        add_defines(source_define)
        apply_fallbacks()
        for _, package in ipairs(core_packages) do
            add_packages(package)
        end
end

if build_python then
    target("openvlsipy")
        set_kind("shared")
        set_prefixname("")
        add_files("src/openvlsipy/module.cpp", path.join(nanobind_root, "src", "nb_combined.cpp"))
        add_deps("openvlsilib")
        add_defines(source_define)
        add_includedirs("include", python_include, path.join(nanobind_root, "include"), path.join(nanobind_root, "src"),
                        generated_include_dir)
        if os.isdir(robin_map_inc) then
            add_includedirs(robin_map_inc)
        end
        before_build(function (target)
            local py_bin = os.getenv("OPENVLSI_PYTHON") or (is_windows and "python" or "python3")
            os.execv(py_bin, {path.join(os.projectdir(), "scripts", "gen_openvlsipy_embedded.py"),
                                  path.join(generated_include_dir, "openvlsipy_embedded.hpp")})
        end)
        after_build(function (target)
            local py = os.getenv("OPENVLSI_PYTHON") or python_exe
            local stub_out = path.join(target:targetdir(), "openvlsipy.pyi")
            os.execute('"' .. py .. '" -m nanobind.stubgen -m openvlsipy -i "' .. target:targetdir() ..
                       '" -o "' .. stub_out .. '" -q >/dev/null 2>&1 || true')
        end)
        apply_toolchain_flags()
        apply_fallbacks()
        for _, package in ipairs(core_packages) do
            add_packages(package)
        end
        if python_libdir then
            add_linkdirs(python_libdir)
        end
        add_links(python_lib)
        if is_linux then
            add_links("dl")
        end
        if not is_windows then
            -- Embed the same link directories the target uses so the extension
            -- imports without LD_LIBRARY_PATH for xmake package libs and a
            -- non-system Python shared library. "@loader_path"/$ORIGIN covers
            -- sibling libraries next to the extension.
            local loader_rpath = is_macos and "@loader_path" or "$ORIGIN"
            before_link(function (target)
                local seen = {}
                local function add_rpath(dir)
                    if dir and dir ~= "" and not seen[dir] then
                        seen[dir] = true
                        target:add("rpathdirs", dir)
                    end
                end
                local pkgs = target:pkgs()
                local names = {}
                for name in pairs(pkgs) do
                    table.insert(names, name)
                end
                table.sort(names)
                for _, name in ipairs(names) do
                    for _, dir in ipairs(table.wrap(pkgs[name]:get("linkdirs") or {})) do
                        add_rpath(dir)
                    end
                end
                add_rpath(python_libdir)
                add_rpath(loader_rpath)
            end)
        end
        add_installfiles("python/openvlsipy_pcells.py", {prefixdir = "share/openvlsi/python"})
        add_installfiles("python/openvlsipy_sim.py", {prefixdir = "share/openvlsi/python"})
        add_installfiles("assets/simulation/report_runner.py", {prefixdir = "share/openvlsi/assets/simulation"})
        add_installfiles("assets/layout/procedural_runner.py", {prefixdir = "share/openvlsi/assets/layout"})
        add_installfiles("assets/layout/generators/*.py", {prefixdir = "share/openvlsi/assets/layout/generators"})
end

local test_jobs = os.getenv("OPENVLSI_BUILD_JOBS") or "2"

local function active_build_dir()
    return path.absolute(path.join(get_config("builddir") or "build",
                                   tostring(get_config("plat") or os.host()),
                                   tostring(get_config("arch") or os.arch()),
                                   is_mode("release") and "release" or "debug"))
end

local function run_py(env, script, args)
    local python = os.getenv("OPENVLSI_PYTHON") or (is_host("windows") and "python" or "python3")
    local argv = {script}
    for _, a in ipairs(args or {}) do
        table.insert(argv, a)
    end
    os.execv(python, argv, {envs = env})
end

local function run_fast_tests()
    local env = {OPENVLSI_BUILD_DIR = active_build_dir()}
    if not is_plat("windows", "mingw") then
        os.execv("xmake", {"build", "-j", test_jobs, "-y", "doctest"}, {envs = env})
        os.execv("xmake", {"run", "doctest"}, {envs = env})
    else
        print("the doctest suite is not available on Windows; running Python smoke tests only")
    end
    os.execv("xmake", {"build", "-j", test_jobs, "-y", "openvlsi-cli", "openvlsi-mcp"}, {envs = env})
    run_py(env, "tests/mcp_tools_smoke.py", {"--suite", "fast"})
    run_py(env, "tests/docs_parity_test.py", {})
    run_py(env, "tests/openvlsipy_sim_tests.py", {})
    run_py(env, "tests/openvlsipy_report_runner_tests.py", {})
    run_py(env, "tests/procedural_composition_test.py", {})
    run_py(env, "tests/procedural_router_test.py", {})
end

task("test")
    on_run(run_fast_tests)
    set_menu {usage = "Run the fast test suite (doctest + headless Python smoke tests, no external tools)"}

task("test-fast")
    on_run(run_fast_tests)
    set_menu {usage = "Alias for xmake test (fast test suite)"}

task("test-external")
    on_run(function ()
        local env = {OPENVLSI_BUILD_DIR = active_build_dir()}
        run_py(env, "tests/mcp_tools_smoke.py", {"--suite", "external"})
    end)
    set_menu {usage = "Run external-tool simulation smoke tests (iverilog, vvp, ngspice)"}

task("test-python")
    on_run(function ()
        local env = {OPENVLSI_BUILD_DIR = active_build_dir()}
        run_py(env, "tests/mcp_tools_smoke.py", {"--suite", "all"})
        run_py(env, "tests/openvlsipy_api_tests.py", {})
        run_py(env, "tests/openvlsipy_smoke.py", {})
        run_py(env, "tests/openvlsipy_sim_tests.py", {})
        run_py(env, "tests/package_pcells_test.py", {})
        run_py(env, "tests/openvlsipy_report_runner_tests.py", {})
        run_py(env, "tests/procedural_composition_test.py", {})
        run_py(env, "tests/procedural_router_test.py", {})
    end)
    set_menu {usage = "Run MCP and Python integration tests"}

task("format")
    on_run(function ()
        for _, file in ipairs(os.files("include/**.hpp|src/**.cpp|tests/**.cpp")) do
            os.exec("clang-format -i " .. file)
        end
    end)

task("build-fingerprint")
    on_run(function ()
        local py = os.getenv("OPENVLSI_PYTHON") or "python3"
        local script = "import os, subprocess; c = os.environ.get('OPENVLSI_BUILD_COMMIT', ''); "
            .. "c = c or (subprocess.run(['git','rev-parse','--short=12','HEAD'], capture_output=True, text=True).stdout.strip()); "
            .. "print('OPENVLSI_BUILD_COMMIT=' + (c or 'unknown'))"
        os.execv(py, {"-c", script})
        print("OPENVLSI_BUILD_TIME=" .. build_time)
    end)
    set_menu {usage = "Print the computed build commit and timestamp fingerprint"}

task("docs")
    on_run(function ()
        os.exec("sphinx-build -b html docs docs/_build")
    end)
    set_menu {usage = "Build the Sphinx documentation site"}

task("openroad-sdk")
    on_run(function ()
        os.exec("bash scripts/build-openvlsi-openroad.sh")
    end)
    set_menu {usage = "Build the pinned C++ OpenROAD backend"}

-- ---------------------------------------------------------------------------
-- Release packaging
-- ---------------------------------------------------------------------------

local xpack_targets = {"openvlsi-cli", "openvlsi-mcp", "openvlsi-pkg"}
if build_gui then
    table.insert(xpack_targets, 1, "openvlsi")
end

local xpack_formats
if is_windows then
    xpack_formats = {"nsis", "zip"}
elseif is_macos then
    xpack_formats = {"zip"}
else
    xpack_formats = {"targz", "zip"}
end

xpack("openvlsi")
    set_formats(xpack_formats)
    set_title("OpenVLSI - Programmable Integrated-Circuit Design Environment")
    set_description("Schematic capture, IC layout, analog simulation, analysis, and programmable design workflows.")
    set_homepage("https://github.com/openvlsi/openvlsi")
    set_author("OpenVLSI contributors")
    set_license("MIT")
    set_licensefile("LICENSE")
    set_basename("openvlsi-v$(version)-$(plat)-$(arch)")
    set_iconfile("assets/openvlsi.ico")
    add_targets(xpack_targets)
    add_installfiles("symbols/*.svg", {prefixdir = "share/openvlsi/symbols"})
    add_installfiles("symbols/*.toml", {prefixdir = "share/openvlsi/symbols"})
    add_installfiles("assets/icons/(**)", {prefixdir = "share/openvlsi/assets/icons"})
    add_installfiles("assets/layout/(*.py)", {prefixdir = "share/openvlsi/assets/layout"})
    add_installfiles("assets/layout/generators/(*.py)", {prefixdir = "share/openvlsi/assets/layout/generators"})
    add_installfiles("assets/simulation/(*.py)", {prefixdir = "share/openvlsi/assets/simulation"})
    add_installfiles("assets/logo.svg", {prefixdir = "share/openvlsi/assets"})
    add_installfiles("assets/logo_dark.svg", {prefixdir = "share/openvlsi/assets"})
    add_installfiles("python/*.py", {prefixdir = "share/openvlsi/python"})
    add_installfiles("README.md", {prefixdir = "share/doc/openvlsi"})
    add_installfiles("LICENSE", {prefixdir = "share/doc/openvlsi"})
    if is_windows then
        -- Bundle the MSYS2/vcpkg runtime DLLs and Qt plugins next to the
        -- executables. Use the MSYS2 bash explicitly: Windows ships a WSL
        -- bash.exe in System32 that cannot run these scripts.
        local windows_bash = os.getenv("OPENVLSI_BASH") or "bash"
        after_installcmd(function (package, batchcmds)
            batchcmds:runv(windows_bash, {path.join(os.projectdir(), "scripts", "bundle-windows-runtime.sh"),
                                          package:installdir()})
        end)
    elseif is_macos then
        after_installcmd(function (package, batchcmds)
            batchcmds:runv("bash", {path.join(os.projectdir(), "scripts", "bundle-macos-runtime.sh"),
                                    package:installdir()})
        end)
    end
