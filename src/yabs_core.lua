local M = {}

M.C_EXTENSIONS = {
    c = true,
    h = true,
    cpp = true,
    cc = true,
    ["c++"] = true,
    hpp = true,
    hh = true,
    ["h++"] = true,
    cxx = true,
    hxx = true,
}

local function parse_d(path)
    local file = io.open(path, "r")
    if file == nil then
        return {}
    end
    local contents = file:read("*a")
    file:close()
    contents = contents:gsub("\\\r?\n", "")
    local deps = {}
    local collect = false
    local escape = 0
    local d = ""
    for i = 1, #contents do
        local c = contents:sub(i, i)
        if escape > 0 and collect then
            d = d .. c
        elseif collect then
            if c == "\\" then
                escape = 2
            elseif c:match("%s") then
                if #d > 0 then
                    table.insert(deps, d)
                end
                d = ""
            else
                d = d .. c
            end
        elseif escape == 0 then
            if c == "\\" then
                escape = 2
            else
                if c == ":" then
                    collect = true
                end
            end
        end
        if escape > 0 then
            escape = escape - 1
        end
    end
    if #d > 0 then
        table.insert(deps, d)
    end
    return deps
end

local function ar()
    if commandExists("ar") then
        return "ar"
    elseif commandExists("llvm-ar") then
        return "llvm-ar"
    end
end


M.GCC = newDriver {
    "gcc",
    cpp = "g++",
    --TASK(20261216-030542-793-n6-c32126de): make this properly handle dependencies with spaces in the name
    deps_parse = parse_d,
    ar = function(output)
        return { ar(), "rcs", output }
    end,
    shared = function()
        return "-fPIC", "-shared"
    end,
    dep_name = function(output)
        return output .. ".d"
    end,
    deps = function(output)
        return "-MMD", "-MF", output
    end,
    compile = function()
        return "-fPIC", "-c"
    end,
    include = function(path)
        return "-I", path
    end,
    define = function(name, value)
        if value == nil then
            return "-D" .. name
        else
            return "-D" .. name .. "=" .. '"' .. value .. '"'
        end
    end,
    optimize = function(level)
        return '-O' .. level
    end,
    debug_info = function()
        return "-g"
    end,
    standard = function(standard)
        return "-std=" .. standard
    end,
    output = function(path)
        return "-o", path
    end,
    link = function(name, type)
        local out = "-Wl,-B"
        if type == STATIC then
            out = out .. "static"
        elseif type == DYNAMIC then
            out = out .. "dynamic"
        else
            return "-l" .. name
        end
        return out, "-l" .. name
    end,
    search_link = function(path)
        return "-L", path
    end,
    sanitize = function()
        return "-fsanitize=address,undefined", "-fno-omit-frame-pointer"
    end,
}

M.CLANG = newDriver {
    "clang",
    cpp = "clang++",
    --TASK(20261216-030542-793-n6-c32126de): make this properly handle dependencies with spaces in the name
    deps_parse = parse_d,
    ar = function(output)
        return { ar(), "rcs", output }
    end,
    shared = function()
        return "-fPIC", "-shared"
    end,
    dep_name = function(output)
        return output .. ".d"
    end,
    deps = function(output)
        return "-MMD", "-MF", output
    end,
    compile = function()
        return "-fPIC", "-c"
    end,
    include = function(path)
        return "-I", path
    end,
    define = function(name, value)
        if value == nil then
            return "-D" .. name
        else
            return "-D" .. name .. "=" .. '"' .. value .. '"'
        end
    end,
    optimize = function(level)
        return '-O' .. level
    end,
    debug_info = function()
        return "-g"
    end,
    standard = function(standard)
        return "-std=" .. standard
    end,
    output = function(path)
        return "-o", path
    end,
    link = function(name, type)
        local out = "-Wl,-B"
        if type == STATIC then
            out = out .. "static"
        elseif type == DYNAMIC then
            out = out .. "dynamic"
        else
            return "-l" .. name
        end
        return out, "-l" .. name
    end,
    search_link = function(path)
        return "-L", path
    end,
    sanitize = function()
        return "-fsanitize=address,undefined", "-fno-omit-frame-pointer"
    end,
}

local function random_bytes(n)
    local bytes = {}
    for i = 1, n do
        bytes[i] = string.char(math.random(0, 255))
    end
    return table.concat(bytes)
end
local function random_id(n)
    return (random_bytes(n):gsub(".", function(c)
        return string.format("%02x", string.byte(c))
    end))
end

local function handle_deps(obj)
    if not obj.libs then return end
    local lib_dir = pathJoin(USER_DATA_PREFIX, "yabs")
    if not exists(lib_dir) then
        mkdir(lib_dir)
    end
    lib_dir = pathJoin(lib_dir, "libs")
    if not exists(lib_dir) then
        mkdir(lib_dir)
    end

    local old = getcwd()

    obj.search_link = obj.search_link or {}
    obj.includes = obj.includes or {}

    for _, value in ipairs(obj.libs) do
        ::redo::
        if value.path ~= nil then
            chdir(old)
            chdir(value.path) -- may be a relative path
            if value.include then
                table.insert(obj.includes, pathJoin(value.path, value.include))
            end
            if value.libs then
                table.insert(obj.search_link, pathJoin(value.path, value.libs))
            end
            if not value.no_build then
                os.execute(value.make_command)
            end
        elseif value.git ~= nil then
            chdir(lib_dir)
            local name = value.git:match("([^/]+)%.git$") or value.git:match("([^/]+)$")
            value.path = pathJoin(lib_dir, name)
            if not exists(value.path) then
                if value.tag then
                    run("mkdir", { name })
                    chdir(name)
                    run("git", { "init" })
                    run("git", { "remote", "add", "origin", value.git })
                    run("git", { "fetch", "--depth", "1", "origin", value.tag })
                    run("git", { "checkout", "FETCH_HEAD" })
                else
                    local t = { "clone", "--depth", "1", "--single-branch" }
                    if value.branch then
                        table.insert(t, "-b")
                        table.insert(t, value.branch)
                    end
                    table.insert(t, value.git)
                    table.insert(t, name)
                    run("git", t)
                end
            else
                value.no_build = true
            end
            goto redo
        end
    end
    chdir(old)
end

local done_build = {}

local function do_dirs(obj)
    local build_dir = obj.build_dir or "build"
    if done_build[build_dir] then
        return build_dir, done_build[build_dir][1], done_build[build_dir][2], done_build[build_dir][3]
    end
    local base_dir = "_" .. obj[1] .. "_dir:" .. random_id(5)
    local config_dir = "_" .. obj[1] .. "_dir_" .. CONFIG .. ":" .. random_id(5)
    local targetDir = pathJoin(build_dir, CONFIG)
    done_build[build_dir] = { base_dir, config_dir, targetDir }
    dir {
        base_dir,
        dir = build_dir,
        hidden = true,
        depends = obj.depends,
    }
    dir {
        config_dir,
        dir = targetDir,
        hidden = true,
        depends = { base_dir }
    }
    return build_dir, base_dir, config_dir, targetDir
end

local function comp_sources(obj, config_dir, targetDir)
    local link_depends = obj.depends or {}
    table.insert(link_depends, config_dir)
    local link_src = {}

    for _, source in ipairs(obj.sources) do
        local name_ext = fileName(source)
        local name, ext = removeExtension(name_ext)
        if not M.C_EXTENSIONS[ext] then
            table.insert(link_src, source)
        else
            local obj_name = name .. SYSTEM_OBJECT
            local obj_path = pathJoin(targetDir, obj_name)
            local n = "_" .. obj[1] .. "_dir_" .. CONFIG .. "_" .. name_ext .. ":" .. random_id(5)
            cc_object {
                n,
                hidden = true,
                depends = { config_dir },
                sources = { source },
                includes = obj.includes,
                output = obj_path,
            }
            table.insert(link_src, obj_path)
            table.insert(link_depends, n)
        end
    end
    return link_depends, link_src
end


function M.library(obj)
    obj.type = obj.type or BOTH
    local _build_dir, _base_dir, config_dir, targetDir = do_dirs(obj)
    local link_depends, link_src = comp_sources(obj, config_dir, targetDir)

    local C = {}
    local n = {}
    local d = {}

    if obj.type == SHARED or obj.type == BOTH then
        handle_deps(obj)
        local link_n = "_" .. obj[1] .. "_dir_shared_" .. CONFIG .. ":" .. random_id(5)
        local shared_out = pathJoin(targetDir, obj[1]) .. SYSTEM_SHARED

        cc_shared {
            link_n,
            sources = link_src,
            libs = obj.libs,
            hidden = true,
            output = shared_out,
            depends = link_depends,
            search_link = obj.search_link,
        }
        n.out = shared_out
        table.insert(d, link_n)
    end
    if obj.type == BOTH then
        C.shared = n
        n = {}
    end
    if obj.type == STATIC or obj.type == BOTH then
        local link_n = "_" .. obj[1] .. "_dir_static_" .. CONFIG .. ":" .. random_id(5)
        local static_out = pathJoin(targetDir, obj[1]) .. SYSTEM_STATIC
        cc_archive {
            link_n,
            sources = link_src,
            hidden = true,
            output = static_out,
            depends = link_depends,
        }
        n.out = static_out
        table.insert(d, link_n)
    end
    if obj.type == BOTH then
        C.static = n
        n = C
    end
    command {
        obj[1],
        hidden = obj.hidden,
        run_if_change = true,
        depends = d
    }
    return n
end

function M.executable(obj)
    local _build_dir, _base_dir, config_dir, targetDir = do_dirs(obj)

    handle_deps(obj)

    local link_depends, link_src = comp_sources(obj, config_dir, targetDir)

    local link_n = "_" .. obj[1] .. "_dir_executable_" .. CONFIG .. ":" .. random_id(5)
    local exe_out = pathJoin(targetDir, obj[1]) .. SYSTEM_EXECUTABLE

    cc_executable {
        link_n,
        sources = link_src,
        -- TASK(20261213-153042-234-n6-54e675f7): have it parse libraries and actually do stuff instead of the more basic version cc_executable uses
        libs = obj.libs,
        hidden = true,
        output = exe_out,
        depends = link_depends,
        search_link = obj.search_link,
    }
    command {
        obj[1],
        hidden = obj.hidden,
        run_if_change = true,
        depends = {
            link_n
        }
    }
    local C = {
        out = exe_out
    }

    function C:run(args, env)
        print(("[Info]: running '%s'"):format(self.out))
        run(self.out, args, env or {})
    end

    function C:install(prefix)
        prefix = prefix or USER_BIN_PREFIX
        print(("[Info]: installing to '%s'"):format(prefix))
        install(self.out, prefix)
    end

    return C
end

return M
