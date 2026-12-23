-- launcher.lua: загрузка и выбор официальных версий Mindustry
-- Автор: Елчинян Арен Артурович, 2026
-- Подсистема: пакет Mindustry
-- Первое изменение: 27.11.2026, последнее изменение: 27.11.2026
-- Статус доступа: общедоступный

local API = "https://api.github.com/repos/Anuken/Mindustry"
local SYSTEM = "/usr/share/games/mindustry"
local NATIVES = SYSTEM .. "/synapse-natives.jar"
local AGENT = "/usr/share/java/synapse-compat.jar"
local DEFAULT = "v160.8"
local SYSTEM_HASH = {
    ["Mindustry.jar"] = "6dd6da921d5021a84823456e05b477ee8de8511990d40de850b37dd0905152f2",
    ["server-release.jar"] = "faeaf247a8b622de940181a96cb21cb20692d3c3da4e8ac3f79cb4af5059aa6c"
}
local MAX_API = 4 * 1024 * 1024
local MAX_JAR = 256 * 1024 * 1024

local function fail(message)
    error(message, 0)
end

local function quote(value)
    return "'" .. value:gsub("'", "'\\''") .. "'"
end

local function command(line)
    local ok, _, code = os.execute(line)
    return ok == true, code or 1
end

local function capture(line)
    local pipe = assert(io.popen(line, "r"))
    local output = pipe:read("*a")
    local ok = pipe:close()
    return ok and output or nil
end

local function exists(path)
    local file = io.open(path, "rb")
    if not file then return false end
    file:close()
    return true
end

local function size(path)
    local file = assert(io.open(path, "rb"))
    local length = assert(file:seek("end"))
    file:close()
    return length
end

local function read_file(path, limit)
    local file = assert(io.open(path, "rb"))
    local body = file:read(limit + 1)
    file:close()
    if #body > limit then fail("файл слишком велик") end
    return body
end

local function make_dir(path)
    if not command("/bin/mkdir -p " .. quote(path)) then
        fail("не удалось создать каталог " .. path)
    end
end

local function temporary(directory)
    local result = capture("/bin/mktemp " .. quote(directory .. "/.mindustry.XXXXXXXX"))
    if not result then fail("не удалось создать временный файл") end
    return (result:gsub("%s+$", ""))
end

local function write_atomic(path, content)
    local parent = path:match("^(.*)/[^/]+$")
    local temp = temporary(parent)
    local ok, result = pcall(function()
        local file = assert(io.open(temp, "wb"))
        assert(file:write(content))
        assert(file:close())
        assert(os.rename(temp, path))
    end)
    os.remove(temp)
    if not ok then fail(result) end
end

local function sha256(path)
    local output = capture("/bin/sha256sum " .. quote(path))
    local digest = output and output:match("^([0-9a-f]+)%s")
    if not digest or #digest ~= 64 then fail("не удалось проверить SHA-256: " .. path) end
    return digest
end

-- Разобрать JSON GitHub без дополнительных библиотек Lua.
local function decode_json(source)
    local at = 1
    local parse_value
    local function space()
        while source:sub(at, at):match("%s") do at = at + 1 end
    end
    local function string_value()
        if source:sub(at, at) ~= '"' then fail("неверная строка JSON") end
        at = at + 1
        local parts = {}
        while at <= #source do
            local char = source:sub(at, at)
            at = at + 1
            if char == '"' then return table.concat(parts) end
            if char == "\\" then
                local escape = source:sub(at, at)
                at = at + 1
                local simple = {['"']='"', ['\\']='\\', ['/']='/', b='\b', f='\f', n='\n', r='\r', t='\t'}
                if simple[escape] then
                    char = simple[escape]
                elseif escape == "u" then
                    local hex = source:sub(at, at + 3)
                    if not hex:match("^%x%x%x%x$") then fail("неверный Unicode в JSON") end
                    local code = tonumber(hex, 16)
                    at = at + 4
                    if code >= 0xD800 and code <= 0xDBFF then
                        if source:sub(at, at + 1) ~= "\\u" then fail("неверная пара Unicode") end
                        local lower = source:sub(at + 2, at + 5)
                        if not lower:match("^%x%x%x%x$") then fail("неверная пара Unicode") end
                        lower = tonumber(lower, 16)
                        if lower < 0xDC00 or lower > 0xDFFF then fail("неверная пара Unicode") end
                        code = 0x10000 + (code - 0xD800) * 1024 + lower - 0xDC00
                        at = at + 6
                    end
                    char = utf8.char(code)
                else
                    fail("неверное экранирование JSON")
                end
            elseif char:byte() < 32 then
                fail("управляющий символ в JSON")
            end
            parts[#parts + 1] = char
        end
        fail("незакрытая строка JSON")
    end
    function parse_value()
        space()
        local char = source:sub(at, at)
        if char == '"' then return string_value() end
        if char == "{" then
            at = at + 1
            local object = {}
            space()
            if source:sub(at, at) == "}" then at = at + 1; return object end
            repeat
                space()
                local key = string_value()
                space()
                if source:sub(at, at) ~= ":" then fail("неверный объект JSON") end
                at = at + 1
                object[key] = parse_value()
                space()
                char = source:sub(at, at)
                at = at + 1
                if char ~= "," and char ~= "}" then fail("неверный объект JSON") end
            until char == "}"
            return object
        end
        if char == "[" then
            at = at + 1
            local array = {}
            space()
            if source:sub(at, at) == "]" then at = at + 1; return array end
            repeat
                array[#array + 1] = parse_value()
                space()
                char = source:sub(at, at)
                at = at + 1
                if char ~= "," and char ~= "]" then fail("неверный массив JSON") end
            until char == "]"
            return array
        end
        for _, literal in ipairs({"true", "false", "null"}) do
            if source:sub(at, at + #literal - 1) == literal then
                at = at + #literal
                if literal == "true" then return true end
                if literal == "false" then return false end
                return nil
            end
        end
        local number = source:sub(at):match("^%-?%d+%.?%d*[eE]?[+%-]?%d*")
        if number and tonumber(number) then
            at = at + #number
            return tonumber(number)
        end
        fail("неверное значение JSON")
    end
    local value = parse_value()
    space()
    if at <= #source then fail("лишние данные JSON") end
    return value
end

local function fetch(url, target, limit, api, digest)
    local directory = target:match("^(.*)/[^/]+$")
    make_dir(directory)
    local temp = temporary(directory)
    local status
    local ok, result = pcall(function()
        local line = "/bin/curl -fsSL --proto '=https' --proto-redir '=https' --max-time " ..
            (api and "20" or "180") .. " --max-filesize " .. limit ..
            " -H 'User-Agent: SynapseOS-Mindustry-Launcher'"
        if api then
            line = line .. " -H 'Accept: application/vnd.github+json'" ..
                " -H 'X-GitHub-Api-Version: 2022-11-28'"
        end
        local downloaded
        if not api and os.getenv("WAYLAND_DISPLAY") and
            exists("/usr/libexec/mindustry/download-window.sh") and
            exists("/bin/weston-terminal") then
            status = temporary(directory)
            local window = "/bin/env MINDUSTRY_DOWNLOAD_URL=" .. quote(url) ..
                " MINDUSTRY_DOWNLOAD_TARGET=" .. quote(temp) ..
                " MINDUSTRY_DOWNLOAD_STATUS=" .. quote(status) ..
                " MINDUSTRY_DOWNLOAD_LIMIT=" .. quote(tostring(limit)) ..
                " MINDUSTRY_DOWNLOAD_NAME=" .. quote(url:match("[^/]+$") or "Mindustry") ..
                " /bin/weston-terminal --shell=/usr/libexec/mindustry/download-window.sh"
            command(window)
            downloaded = exists(status) and read_file(status, 16) == "ok\n"
        else
            downloaded = command(line .. " -o " .. quote(temp) .. " " .. quote(url))
        end
        if not downloaded then
            fail("не удалось загрузить " .. url)
        end
        if size(temp) > limit then fail("загруженный файл слишком велик") end
        if digest and sha256(temp) ~= digest then fail("контрольная сумма Mindustry не совпала") end
        assert(os.rename(temp, target))
    end)
    os.remove(temp)
    if status then os.remove(status) end
    if not ok then fail(result) end
end

local function read_api(path)
    local temp = temporary("/tmp")
    local ok, result = pcall(function()
        fetch(API .. path, temp, MAX_API, true)
        return decode_json(read_file(temp, MAX_API))
    end)
    os.remove(temp)
    if not ok then fail(result) end
    return result
end

local function valid_tag(tag)
    return type(tag) == "string" and tag:match("^v%d+[%d%.]*$") ~= nil and
        not tag:find("%.%.", 1, false) and not tag:match("%.$")
end

local function valid_release(release)
    return type(release) == "table" and valid_tag(release.tag_name) and
        release.draft == false and release.prerelease == false
end

local function releases()
    local list = read_api("/releases?per_page=30")
    if type(list) ~= "table" then fail("неверный ответ GitHub API") end
    local result = {}
    for _, release in ipairs(list) do
        if valid_release(release) then result[#result + 1] = release end
    end
    return result
end

local function release_by_tag(tag)
    local release = read_api("/releases/tags/" .. tag)
    if not valid_release(release) or release.tag_name ~= tag then
        fail("стабильный релиз " .. tag .. " не найден")
    end
    return release
end

local function asset(release, filename)
    local tag = release.tag_name
    local prefix = "https://github.com/Anuken/Mindustry/releases/download/"
    for _, item in ipairs(release.assets or {}) do
        if type(item) == "table" and item.name == filename then
            local digest = type(item.digest) == "string" and item.digest:match("^sha256:([0-9a-f]+)$")
            local url = item.browser_download_url
            if digest and #digest == 64 and url == prefix .. tag .. "/" .. filename then
                return url, digest
            end
        end
    end
    fail("у релиза " .. tag .. " нет проверяемого " .. filename)
end

local function data_directory(kind)
    local override = os.getenv("MINDUSTRY_DATA_DIR")
    if override and override ~= "" then
        if override:sub(1, 1) ~= "/" then fail("MINDUSTRY_DATA_DIR должен быть абсолютным путём") end
        make_dir(override)
        return override
    end
    local data = "/var/lib/mindustry/" .. kind
    if kind == "client" then
        local uid = tonumber(capture("/bin/id -u"))
        local owner = tonumber(capture("/bin/stat -c %u " .. quote(data) .. " 2>/dev/null"))
        if uid ~= 0 and (uid ~= owner or not command("test -w " .. quote(data) .. " -a -x " .. quote(data))) then
            local home = os.getenv("HOME")
            if not home or home:sub(1, 1) ~= "/" then fail("недоступен домашний каталог пользователя") end
            data = home .. "/.mindustry"
        end
    end
    make_dir(data)
    return data
end

local function selected_tag(data)
    local file = io.open(data .. "/selected-version", "r")
    if not file then return nil end
    local tag = file:read("*l")
    file:close()
    if not valid_tag(tag) then fail("сохранённая версия Mindustry повреждена") end
    return tag
end

local function cached(kind, data, tag)
    local filename = kind == "client" and "Mindustry.jar" or "server-release.jar"
    local directory = data .. "/versions/" .. tag
    local jar = directory .. "/" .. filename
    local checksum = directory .. "/sha256"
    if not exists(jar) or not exists(checksum) then return nil end
    local digest = read_file(checksum, 128):match("^([0-9a-f]+)%s*$")
    if digest and #digest == 64 and sha256(jar) == digest then return jar end
    return nil
end

local function resolve(kind, data, selected, update)
    local filename = kind == "client" and "Mindustry.jar" or "server-release.jar"
    local tag = selected or (not update and selected_tag(data) or nil)
    if tag then
        local jar = cached(kind, data, tag)
        if jar then
            write_atomic(data .. "/selected-version", tag .. "\n")
            return jar
        end
    end
    local ok, jar = pcall(function()
        local release
        if tag then
            release = release_by_tag(tag)
        else
            release = releases()[1]
            if not release then fail("стабильный релиз Mindustry не найден") end
            tag = release.tag_name
        end
        local url, digest = asset(release, filename)
        local directory = data .. "/versions/" .. tag
        make_dir(directory)
        local target = directory .. "/" .. filename
        if not exists(target) or sha256(target) ~= digest then
            fetch(url, target, MAX_JAR, false, digest)
        end
        if sha256(target) ~= digest then
            os.remove(target)
            fail("контрольная сумма Mindustry не совпала")
        end
        write_atomic(directory .. "/sha256", digest .. "\n")
        write_atomic(data .. "/selected-version", tag .. "\n")
        return target
    end)
    if ok then return jar end
    local fallback = SYSTEM .. "/" .. filename
    if not selected and not update and (tag == nil or tag == DEFAULT) and
            exists(fallback) and sha256(fallback) == SYSTEM_HASH[filename] then
        io.stderr:write("Mindustry: GitHub недоступен, запускаю встроенный " .. DEFAULT .. ": " .. jar .. "\n")
        return fallback
    end
    fail(jar)
end

local function arguments()
    local selected, listing, update = nil, false, false
    local game = {}
    local passthrough = false
    local index = 2
    while index <= #arg do
        local value = arg[index]
        if passthrough then
            game[#game + 1] = value
        elseif value == "--" then
            passthrough = true
        elseif value == "--list-versions" then
            listing = true
        elseif value == "--update" then
            update = true
        elseif value == "--version" then
            index = index + 1
            selected = arg[index]
            if not selected then fail("после --version нужна версия") end
        else
            game[#game + 1] = value
        end
        index = index + 1
    end
    if selected and not valid_tag(selected) then fail("версия должна иметь вид v160.8") end
    if update and selected then fail("--update и --version нельзя использовать вместе") end
    return selected, listing, update, game
end

local function launch(kind, jar, data, game)
    local line = "cd " .. quote(data) .. " && /bin/env XDG_DATA_HOME=" .. quote(data)
    local binary, agent, natives = "/bin/java", AGENT, NATIVES
    if kind == "client" then
        local node = os.getenv("SYNAPSE_RENDER_NODE")
        local nv = SYSTEM .. "/nvidia"
        if node and node:match("^renderD%d%d%d$") and
                os.getenv("__GLX_VENDOR_LIBRARY_NAME") == "nvidia" and
                exists(nv .. "/java") then
            binary, agent, natives = nv .. "/java", nv .. "/synapse-compat.jar", nv .. "/synapse-natives.jar"
        else
            line = line .. " LD_LIBRARY_PATH='/usr/lib:/lib'"
        end
        line = line .. " SDL_VIDEODRIVER=synapse" ..
            " LP_NUM_THREADS=" .. quote(os.getenv("LP_NUM_THREADS") or "2") ..
            " SYNAPSE_HUD=" .. quote(os.getenv("SYNAPSE_HUD") or "0")
    end
    local java = {binary, "-Djava.nio.channels.spi.SelectorProvider=sun.nio.ch.PollSelectorProvider"}
    if kind == "server" then java[#java + 1] = "-Djava.awt.headless=true" end
    java[#java + 1], java[#java + 2] = "-Xms32m", "-Xmx512m"
    if kind == "client" then
        if binary == "/bin/java" and not os.getenv("JAVA_TOOL_OPTIONS") then
            java[#java + 1] = "-XX:+UseSerialGC"
        end
        for _, value in ipairs({"-javaagent:" .. agent .. "=" .. jar,
            "-Dos.name=Linux", "-Dnodiscord=true", "-DSDL2_STATIC=true",
            "-cp", natives .. ":" .. jar, "mindustry.desktop.DesktopLauncher",
            "-width", "900", "-height", "700"}) do java[#java + 1] = value end
    else
        java[#java + 1], java[#java + 2] = "-jar", jar
    end
    for _, value in ipairs(game) do java[#java + 1] = value end
    for _, value in ipairs(java) do line = line .. " " .. quote(value) end
    local ok, code = command(line)
    return ok and 0 or code
end

local function main()
    local kind = arg[1]
    if kind ~= "client" and kind ~= "server" then fail("ожидается режим client или server") end
    local selected, listing, update, game = arguments()
    if listing then
        for _, release in ipairs(releases()) do print(release.tag_name) end
        return 0
    end
    if kind == "client" and (not exists(NATIVES) or not exists(AGENT)) then
        fail("для клиента нужен пакет mindustry-desktop")
    end
    local data = data_directory(kind)
    return launch(kind, resolve(kind, data, selected, update), data, game)
end

local ok, result = pcall(main)
if not ok then
    io.stderr:write("Mindustry: " .. tostring(result) .. "\n")
    os.exit(1)
end
os.exit(result)
