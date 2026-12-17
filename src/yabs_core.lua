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

M.GCC = newDriver {
    "gcc",
    cpp = "g++",
    --TASK(20261216-030542-793-n6-c32126de): make this properly handle dependencies with spaces in the name
    deps_parse = parse_d,
    dep_name = function(output)
        return output .. ".d"
    end,
    deps = function(output)
        return "-MMD", "-MF", output
    end,
    compile = function()
        return "-c"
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
    dep_name = function(output)
        return output .. ".d"
    end,
    deps = function(output)
        return "-MMD", "-MF", output
    end,
    compile = function()
        return "-c"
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

function M.executable(obj)
    local build_dir = obj.build_dir or "build"

    local base_dir = "_" .. obj[1] .. "_dir:" .. random_id(5)
    dir {
        base_dir,
        dir = build_dir,
        hidden = true,
        depends = obj.depends,
    }
    local config_dir = "_" .. obj[1] .. "_dir_" .. CONFIG .. ":" .. random_id(5)
    local targetDir = pathJoin(build_dir, CONFIG)
    dir {
        config_dir,
        dir = targetDir,
        hidden = true,
        depends = { base_dir }
    }
    local link_depends = { config_dir }
    local link_src = {}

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
            os.execute(value.make_command)
        elseif value.git ~= nil then
            chdir(lib_dir)
            local name = value.git:match("([^/]+)%.git$") or value.git:match("([^/]+)$")
            value.path = pathJoin(lib_dir, name)
            if not exists(value.path) then
                run("git", { "clone", "-b", value.branch or "main", value.git, name })
            end
            goto redo
        end
    end
    chdir(old)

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

    function C:run(args)
        print(("[Info]: running '%s'"):format(self.out))
        run(self.out, args)
    end

    function C:install(prefix)
        prefix = prefix or USER_BIN_PREFIX
        print(("[Info]: installing to '%s'"):format(prefix))
        install(self.out, prefix)
    end

    return C
end

return M
