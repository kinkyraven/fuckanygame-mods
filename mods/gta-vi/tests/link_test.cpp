// Exercise the plugin with a fake VISE host and an exclusive local receiver.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <vise.hpp>
#include <vise_natives.hpp>

#include <bit>
#include <cstdlib>
#include <iostream>
#include <string>

#ifndef GTA_VITALS_TEST_PORT
#define GTA_VITALS_TEST_PORT 42425
#endif

namespace {
vise_tick_fn tick = nullptr;
int frame = 0;
int hp = 200;
int stars = 0;
bool missing = false;

void check(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

vise_status_t VISE_CALL invoke(void*, uint64_t hash, vise_native_ctx_v1* call) {
    using namespace vise::natives;
    call->return_count = 1;
    auto& result = call->returns[0];
    if (hash == MISC::GET_FRAME_COUNT) result = frame;
    else if (hash == PLAYER::GET_PLAYER_PED) {
        call->return_count = 2;
        result = 7;
        call->returns[1] = 8;
    } else if (!call->arg_count) {
        if (hash == CLOCK::GET_CLOCK_HOURS) result = 22;
        else if (hash == CLOCK::GET_CLOCK_MINUTES) result = 15;
        else if (hash == CLOCK::_IS_NIGHT_TIME || hash == MAP::IS_WAYPOINT_ACTIVE) result = 1;
        else if (hash == AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON && frame <= 2) result = 1;
        else return VISE_ERR_NOT_FOUND;
    } else if (hash == PLAYER::IS_PLAYER_BEING_ARRESTED) {
        check(call->arg_count == 3 && call->args[0] == 7 && call->args[1] == 8 && call->args[2] == 0, "arrest query");
        result = 0;
    } else if (hash == LAW::_HAS_ENTITY_CRIMES_FOR_FACTION_TYPE) {
        check(call->arg_count == 6 && call->args[0] == 7 && call->args[1] == 8 && call->args[2] == 0 &&
              call->args[3] == 7 && call->args[4] == 8 && call->args[5] == 0, "local offender only");
        result = frame >= 3;
    } else if (hash == LAW::_GET_WANTED_INCIDENT_FOR_PED) {
        check(call->arg_count == 4 && call->args[0] == 7 && call->args[1] == 8 &&
              call->args[2] == 0 && call->args[3] == 0, "current player incident");
        result = frame >= 6 ? 42 : -1;
    } else if (hash == ENTITY::GET_ENTITY_COORDS) {
        check(call->arg_count == 3 && call->args[0] == 7 && call->args[1] == 8 && call->args[2] == 1,
              "local player position");
        call->return_count = 2;
        result = 0x400000003f800000ULL;
        call->returns[1] = 0x40400000;
    } else if (hash == EVENT::IS_SHOCKING_EVENT_IN_SPHERE) {
        check(call->arg_count == 4 && call->args[0] == 248 && call->args[1] == 0x400000003f800000ULL &&
              call->args[2] == 0x40400000 && call->args[3] == std::bit_cast<uint32_t>(60.f),
              "nearby witness call");
        result = frame >= 5;
    } else if (hash == PED::GET_VEHICLE_PED_IS_USING) {
        check(call->arg_count == 3 && call->args[0] == 7 && call->args[1] == 8 &&
              call->args[2] == 0, "current vehicle only");
        call->return_count = 2;
        result = frame == 1 ? 0 : 9;
        call->returns[1] = frame == 1 ? 0 : 10;
    } else if (call->args[0] == 9) {
        check(call->arg_count == 2 && call->args[1] == 10, "vehicle handle");
        if (hash == ENTITY::DOES_ENTITY_EXIST) result = 1;
        else if (hash == ENTITY::GET_ENTITY_SPEED) result = std::bit_cast<uint32_t>(10.f);
        else if (hash == VEHICLE::GET_VEHICLE_BODY_HEALTH) result = std::bit_cast<uint32_t>(0.75f);
        else if (hash == VEHICLE::GET_VEHICLE_ENGINE_HEALTH) result = std::bit_cast<uint32_t>(0.5f);
        else return VISE_ERR_NOT_FOUND;
    } else {
        check(call->arg_count == 2 && call->args[0] == 7 && call->args[1] == 8, "ped handle");
        if (hash == ENTITY::DOES_ENTITY_EXIST) result = 1;
        else if (hash == ENTITY::GET_ENTITY_HEALTH && !missing) result = hp;
        else if (hash == PED::GET_PED_MAX_HEALTH) result = 200;
        else if (hash == ENTITY::IS_ENTITY_DEAD) result = hp == 0;
        else if (hash == PED::IS_PED_SHOOTING) result = frame == 2;
        else if (hash == PLAYER::GET_PLAYER_WANTED_LEVEL) result = stars;
        else if (hash == LAW::ARE_WITNESSES_ACTIVE) result = frame >= 4;
        else if (hash == PED::_GET_PED_TOTAL_ARMOUR) result = std::bit_cast<uint32_t>(20.f);
        else if (hash == ENTITY::GET_ENTITY_SPEED) result = std::bit_cast<uint32_t>(2.f);
        else return VISE_ERR_NOT_FOUND;
    }
    return VISE_OK;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    WSADATA data{};
    check(argc == 3 && WSAStartup(MAKEWORD(2, 2), &data) == 0, "startup");
    const SOCKET receiver = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    const BOOL exclusive = TRUE;
    check(!setsockopt(receiver, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                      reinterpret_cast<const char*>(&exclusive), sizeof(exclusive)), "exclusive");
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(GTA_VITALS_TEST_PORT);
    if (bind(receiver, reinterpret_cast<sockaddr*>(&addr), sizeof(addr))) {
        std::cerr << "Cannot reserve port " << GTA_VITALS_TEST_PORT << ", no test data sent\n";
        return 77;
    }
    const DWORD wait = 1500;
    check(!setsockopt(receiver, SOL_SOCKET, SO_RCVTIMEO,
                      reinterpret_cast<const char*>(&wait), sizeof(wait)), "timeout");
    auto receive = [&] {
        char bytes[4096];
        const int count = recv(receiver, bytes, sizeof(bytes), 0);
        check(count > 0, "expected a packet");
        return std::string(bytes, count);
    };
    auto check_quiet = [&] {
        fd_set readers{};
        FD_SET(receiver, &readers);
        timeval delay{0, 150000};
        check(select(0, &readers, nullptr, nullptr, &delay) == 0, "unexpected retry");
    };

    auto module = LoadLibraryW(argv[1]);
    check(module != nullptr, "load");
    auto init = reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(module, "vise_plugin_init"));
    auto shutdown = reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(module, "vise_plugin_shutdown"));
    check(init && shutdown, "exports");
    vise_host_api_v1 api{};
    api.size = sizeof(api);
    api.abi_major = VISE_ABI_MAJOR;
    api.abi_minor = VISE_ABI_MINOR;
    api.query_capability = [](void*, vise_str_view_t name, int32_t* found) {
        *found = vise::view(name) == "script_tick" || vise::view(name) == "natives";
        return VISE_OK;
    };
    api.invoke_native = invoke;
    api.register_tick = [](void*, vise_tick_fn fn, void*, vise_handle_t* handle) {
        tick = fn;
        *handle = {1, 1};
        return VISE_OK;
    };
    api.unregister_tick = [](void*, vise_handle_t) { tick = nullptr; return VISE_OK; };
    vise_plugin_info_v1 info{};
    check(init(&api, &info) == VISE_ERR_UNAVAILABLE && !tick, "missing native DLL");
    auto native = LoadLibraryW(argv[2]);
    check(native != nullptr, "load native DLL");
    check(init(&api, &info) == VISE_OK && tick, "init");
    auto advance = [&] {
        ++frame;
        tick(nullptr, 1.0 / 60);
        return receive();
    };
    const auto first = advance();
    check(first.find("active=1\nhealth=100.00\ndead=0\nwanted=0\narmour=20.00\n") != std::string::npos &&
          first.find("speed_kmh=7.2\nin_vehicle=0\n") != std::string::npos &&
          first.find("time_minutes=1335\nnight=1\nwaypoint=1\nradio=1\n") != std::string::npos &&
          first.find('!') == std::string::npos, "baseline");
    hp = 100;
    stars = 2;
    auto hit = advance();
    check(hit.find("speed_kmh=36.0\nin_vehicle=1\nvehicle_health=75.00\nengine_health=50.00\n")
              != std::string::npos &&
          hit.find("shooting=1\nrumble_ready=1\n") != std::string::npos &&
          hit.ends_with("!damage\n!wanted_up\n!vehicle_enter\n!shooting_started\n"), "simultaneous events");
    check(advance().ends_with("crime_active=1\nwitnesses_active=0\npolice_incident=0\n"
                              "!crime_committed\n!shooting_stopped\n"), "crime without report");
    check(advance().ends_with("witnesses_active=1\npolice_incident=0\n!crime_witnessed\n"), "witness");
    check(advance().ends_with("police_incident=0\n!cops_called\n"), "call without report");
    check(advance().ends_with("police_incident=1\n!crime_reported\n"), "report without star change");
    const auto stop = receive();
    check(stop.find("active=0\nhealth=100.00\ndead=0\nwanted=0\n") != std::string::npos &&
          stop.find("speed_kmh=0.0\nin_vehicle=0\n") != std::string::npos &&
          stop.find("shooting=0\nrumble_ready=0\nrumble=0.00\n") != std::string::npos &&
          stop.ends_with("crime_active=0\nwitnesses_active=0\npolice_incident=0\n") &&
          stop.find('!') == std::string::npos, "watchdog");
    check(receive() == stop && receive() == stop, "two stop retries without events");
    check_quiet();
    hp = 50;
    auto resumed = advance();
    check(resumed.find('!') == std::string::npos &&
          resumed.find("health=25.00\n") != std::string::npos &&
          resumed.find("radio=0\n") != std::string::npos, "resume with unavailable radio");
    missing = true;
    check(advance() == stop, "native loss");
    missing = false;
    // A timer callback may have queued a stop immediately before this tick.
    auto recovery = advance();
    for (int i = 0; i < 2 && recovery == stop; ++i) recovery = receive();
    check(recovery.find("active=1\n") != std::string::npos, "tracking");
    check_quiet();
    shutdown(&api);
    check(!tick && receive() == stop && receive() == stop && receive() == stop, "shutdown");
    FreeLibrary(module);
    FreeLibrary(native);
    closesocket(receiver);
    WSACleanup();
}
