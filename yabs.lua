project {
    "yabs",
    supported_compilers = { GCC, CLANG },
    standard = "gnu23",
    default_config = "release",
}

config {
    "debug",
    optimization = 0,
    debug_info = true,
    sanitize = true,
    defines = { "DEBUG", "TOML", VERSION = "debug 0.1.0" },
}

config {
    "release",
    optimization = 2,
    debug_info = false,
    sanitize = false,
    defines = { "NDEBUG", "TOML", VERSION = "0.1.0" },
}

embed {
    "yabs_core",
    output = "include/yabs_core.h",
    input = "src/yabs_core.lua",
}

local exe = executable {
    "yabs",

    sources = {
        "src/main.c",
        "src/lua_funcs.c",
        "src/globals.c",
        "src/drivers.c"
    },

    depends = {
        "yabs_core",
    },

    includes = {
        "include",
    },

    libs = {
        -- Ill figure this out later
        {
            "tomlc17",
            -- path = "...",
            git = "https://github.com/cktan/tomlc17.git",
            branch = "main",
            make_command = "make",
            include = "src/",
            libs = "src/",
            -- link = STATIC
        },
        {
            "lua",
        },
        {
            "m",
        }
    },
}

command {
    "run",
    function(_, rest)
        exe:run(rest)
    end,
    variadic = true,
    depends = { "yabs" }
}

command {
    "install",
    function(args)
        exe:install(args.prefix)
    end,
    depends = { "yabs" },
    args = {
        { "prefix", USER_BIN_PREFIX }
    }
}

command {
    "build",
    run_if_change = true,
    depends = { "yabs" }
}
