
project {
    name = "yabs",
    supported_compilers = { GCC, CLANG },
    standard = "gnu23",
    default_config = "release",
}

config {
    name = "debug",
    optimization = 0,
    debug_info = true,
    defines = { "DEBUG", "TOML" },
}

config {
    name = "release",
    optimization = 2,
    debug_info = false,
    defines = { "NDEBUG", "TOML" },
}

executable {
    name = "yabs",

    sources = {
        "src/main.c",
        "src/lua_funcs.c",
    },

    includes = {
        "include",
    },

    libs = {
        {
            name = "tomlc17",
            -- path = "...",
            git = "https://github.com/cktan/tomlc17.git",
            make_command = "make",
            include = "src/",
            libs = "src/",
            link = STATIC
        },
        {
            "lua",
            link = STATIC,
        },
        {
            "m",
            link = STATIC,
        }
    },
}

command("install", function(args)
    install("yabs", args.prefix)
end, {
    required = 0,
    args = {
        prefix = USER_BIN
    }
})
