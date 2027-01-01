#include "plugin_settings.hpp"
#include "project_info.hpp"
#include "string_utils.hpp"
#include "core_types_parsers.hpp"

namespace msrv::player_foobar2000::settings_store {

namespace {

// {1B099106-8E38-42FF-B5D0-056B0210596E}
const GUID portGuid = {0x1b099106, 0x8e38, 0x42ff, {0xb5, 0xd0, 0x5, 0x6b, 0x2, 0x10, 0x59, 0x6e}};

// {04DF8292-F81D-48F3-B1A2-020B207D8E21}
const GUID allowRemoteGuid = {0x4df8292, 0xf81d, 0x48f3, {0xb1, 0xa2, 0x2, 0xb, 0x20, 0x7d, 0x8e, 0x21}};

// {E6CC7D5D-9874-4256-85A6-90CE90354CB2}
const GUID musicDirsGuid = {0xe6cc7d5d, 0x9874, 0x4256, {0x85, 0xa6, 0x90, 0xce, 0x90, 0x35, 0x4c, 0xb2}};

// {5733DE5F-3E2A-45BD-B62B-44E41C1F1605}
const GUID authRequiredGuid = {0x5733de5f, 0x3e2a, 0x45bd, {0xb6, 0x2b, 0x44, 0xe4, 0x1c, 0x1f, 0x16, 0x5}};

// {6AFEEC45-057B-44DA-8D32-FF4A24740F36}
const GUID authUserGuid = {0x6afeec45, 0x57b, 0x44da, {0x8d, 0x32, 0xff, 0x4a, 0x24, 0x74, 0xf, 0x36}};

// {F252D172-9996-48BE-956A-3A27A2B3FE00}
const GUID authPasswordGuid = {0xf252d172, 0x9996, 0x48be, {0x95, 0x6a, 0x3a, 0x27, 0xa2, 0xb3, 0xfe, 0x0}};

// {65C4C7A5-8B70-420B-B12E-59BE0B5C49FE}
static const GUID allowChangePlaylistsGuid = {0x65c4c7a5, 0x8b70, 0x420b, {0xb1, 0x2e, 0x59, 0xbe, 0xb, 0x5c, 0x49, 0xfe}};

// {7F04EC0F-1D12-4A1D-8B9F-794ACE81ABA8}
static const GUID allowChangeOutputGuid = {0x7f04ec0f, 0x1d12, 0x4a1d, {0x8b, 0x9f, 0x79, 0x4a, 0xce, 0x81, 0xab, 0xa8}};

// {BA409953-BD4D-43D5-90F7-CBBA6785E21A}
static const GUID allowChangeClientConfigGuid = {0xba409953, 0xbd4d, 0x43d5, {0x90, 0xf7, 0xcb, 0xba, 0x67, 0x85, 0xe2, 0x1a}};

constexpr char listSeparator = '\n';

}

cfg_int port(portGuid, MSRV_DEFAULT_PORT);
cfg_bool allowRemote(allowRemoteGuid, true);
cfg_string musicDirs(musicDirsGuid, "");
cfg_bool authRequired(authRequiredGuid, false);
cfg_string authUser(authUserGuid, "");
cfg_string authPassword(authPasswordGuid, "");
cfg_bool allowChangePlaylists(allowChangePlaylistsGuid, true);
cfg_bool allowChangeOutput(allowChangeOutputGuid, true);
cfg_bool allowChangeClientConfig(allowChangeClientConfigGuid, true);

ApiPermissions getPermissions()
{
    auto result = ApiPermissions::NONE;

    if (allowChangePlaylists)
        result |= ApiPermissions::CHANGE_PLAYLISTS;

    if (allowChangeOutput)
        result |= ApiPermissions::CHANGE_OUTPUT;

    if (allowChangeClientConfig)
        result |= ApiPermissions::CHANGE_CLIENT_CONFIG;

    return result;
}

std::vector<std::string> getMusicDirs()
{
    auto value = musicDirs.get();
    StringView dirs(value.get_ptr(), value.get_length());
    return parseValueList<std::string>(dirs, listSeparator);
}

void setMusicDirs(const std::vector<std::string>& dirs)
{
    std::string str;

    for (auto& dir : dirs)
    {
        str.append(dir);
        str.push_back(listSeparator);
    }

    if (!str.empty())
        str.pop_back();

    musicDirs.set(str.c_str());
}

}
