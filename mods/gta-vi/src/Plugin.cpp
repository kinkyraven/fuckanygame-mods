#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>

#include "Vitals.hpp"
#include <vise_game.hpp>

#include <mutex>

#ifdef GTA_VITALS_TEST_PORT
// Fixture builds never create a controller, even when the driver is present.
static void fag_rumble_start() {}
static void fag_rumble_stop() {}
static uint32_t fag_rumble_read() { return 0x10000; }
#else
extern "C" void fag_rumble_start();
extern "C" uint32_t fag_rumble_read();
extern "C" void fag_rumble_stop();
#endif

#ifndef GTA_VITALS_TEST_PORT
#define GTA_VITALS_TEST_PORT 42425
#endif

namespace {
using namespace gta;
using namespace vise::natives;

vise::Host host;
vise_handle_t tick{};
SOCKET udp = INVALID_SOCKET;
PTP_TIMER watchdog = nullptr;

Crime read_crime(const vise::game::NativeInvoker& inv, vise::NativeHandle player) {
    Crime crime;
    // Filter by offender, independent of whether the player is still at the scene.
    crime.record = inv.try_call<bool>(LAW::_HAS_ENTITY_CRIMES_FOR_FACTION_TYPE, player, 0, player, false);
    crime.witnesses = inv.try_call<bool>(LAW::ARE_WITNESSES_ACTIVE, player);
    crime.incident = inv.try_call<int32_t>(LAW::_GET_WANTED_INCIDENT_FOR_PED, player, 0, false);

    // This native takes the game event kind, not its name hash. Sample even without
    // witnesses so a call already in progress cannot fire when a witness appears.
    constexpr int32_t witness_call_for_law = 248; // EVENT_SHOCKING_WITNESS_CALL_FOR_LAW
    const auto pos = inv.try_call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, player, true);
    if (pos && vise::game::is_finite(*pos)) {
        crime.nearby_call = inv.try_call<bool>(EVENT::IS_SHOCKING_EVENT_IN_SPHERE,
                                               witness_call_for_law, *pos, 60.f);
    }
    return crime;
}

// Only the script callback may read game state. A failed native is never a zero-health hit.
std::optional<Sample> read_player(const vise::game::NativeInvoker& inv) {
    auto ped = vise::game::Player::local(inv).ped();
    if (!ped.exists()) return {};
    const auto handle = ped.handle();
    const auto hp = inv.try_call<int32_t>(ENTITY::GET_ENTITY_HEALTH, handle);
    const auto max_hp = inv.try_call<int32_t>(PED::GET_PED_MAX_HEALTH, handle);
    const auto dead = inv.try_call<bool>(ENTITY::IS_ENTITY_DEAD, handle);
    const auto wanted = inv.try_call<int32_t>(PLAYER::GET_PLAYER_WANTED_LEVEL, handle);
    if (!hp || !max_hp || !dead || !wanted) return {};
    Sample sample{handle, *hp, *max_hp, *wanted, *dead};
    if (!*dead && *hp > 0) sample.crime = read_crime(inv, handle);
    sample.armour = inv.try_call<float>(PED::_GET_PED_TOTAL_ARMOUR, handle);
    sample.vehicle = inv.try_call<vise::NativeHandle>(PED::GET_VEHICLE_PED_IS_USING, handle, false);
    auto moving = handle;
    if (sample.vehicle && sample.vehicle->valid()) {
        if (inv.call<bool>(ENTITY::DOES_ENTITY_EXIST, *sample.vehicle)) {
            moving = *sample.vehicle;
            sample.body = inv.try_call<float>(VEHICLE::GET_VEHICLE_BODY_HEALTH, moving);
            sample.engine = inv.try_call<float>(VEHICLE::GET_VEHICLE_ENGINE_HEALTH, moving);
        } else {
            sample.vehicle.reset();
        }
    }
    sample.speed_mps = inv.call<float>(ENTITY::GET_ENTITY_SPEED, moving);
    const auto hours = inv.try_call<int32_t>(CLOCK::GET_CLOCK_HOURS);
    const auto minutes = inv.try_call<int32_t>(CLOCK::GET_CLOCK_MINUTES);
    if (hours && minutes && *hours >= 0 && *hours < 24 && *minutes >= 0 && *minutes < 60)
        sample.time_minutes = 60 * *hours + *minutes;
    sample.night = inv.call<bool>(CLOCK::_IS_NIGHT_TIME);
    sample.waypoint = inv.call<bool>(MAP::IS_WAYPOINT_ACTIVE);
    sample.radio = inv.call<bool>(AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON);
    sample.shooting = inv.try_call<bool>(PED::IS_PED_SHOOTING, handle);
    auto& activity = sample.activity;
    activity.arrested = inv.try_call<bool>(PLAYER::IS_PLAYER_BEING_ARRESTED, handle, false);
    activity.jumping = inv.try_call<bool>(PED::IS_PED_JUMPING, handle);
    activity.ragdoll = inv.try_call<bool>(PED::IS_PED_RAGDOLL, handle);
    activity.sprinting = inv.call<bool>(TASK::IS_PED_SPRINTING, handle);
    activity.falling = inv.call<bool>(PED::IS_PED_FALLING, handle);
    activity.swimming = inv.call<bool>(PED::IS_PED_SWIMMING, handle);
    activity.underwater = inv.call<bool>(PED::IS_PED_SWIMMING_UNDER_WATER, handle);
    activity.on_fire = inv.call<bool>(FIRE::IS_ENTITY_ON_FIRE, handle);
    activity.camera_shake = inv.call<bool>(CAMERA::IS_GAMEPLAY_CAM_SHAKING);
    sample.rumble = Rumble::unpack(fag_rumble_read());
    return sample;
}

bool publish(const Output& output) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(GTA_VITALS_TEST_PORT);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const auto message = output.packet();
    const int size = static_cast<int>(message.size());
    return sendto(udp, message.data(), size, 0,
                  reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == size;
}

std::mutex gate;
Vitals vitals;
std::optional<int32_t> frame;
Millis last_frame = 0;
Millis last_send = 0;
Output last;
unsigned stop_retries = 0;

void rest() {
    vitals.reset();
    if (last.active) {
        last = {};
        publish(last);
        // UDP has no acknowledgement. Repeat the inactive snapshot without events.
        stop_retries = 2;
    }
}

void retry_stop() {
    publish(Output{});
    --stop_retries;
}

// VISE can stop dispatching the script callback entirely when the pause menu opens.
void CALLBACK check_stall(PTP_CALLBACK_INSTANCE, void*, PTP_TIMER) {
    std::lock_guard lock(gate);
    if (stop_retries) retry_stop();
    else if (last.active && GetTickCount64() - last_frame >= timeout) rest();
}

void VISE_CALL on_tick(void*, double) {
    const vise::game::NativeInvoker inv(host);
    const auto current = inv.try_call<int32_t>(MISC::GET_FRAME_COUNT);
    if (current && current == frame) return;
    frame = current;
    const auto sample = current ? read_player(inv) : std::nullopt;

    std::lock_guard lock(gate);
    const auto now = GetTickCount64();
    if (!sample) {
        rest();
        return;
    }
    if (now - last_frame >= timeout) vitals.reset();
    last_frame = now;
    const auto output = vitals.update(*sample);
    if (!output.active) {
        rest();
        return;
    }
    if (output != last || now - last_send >= 100) {
        if (!publish(output)) return;
        stop_retries = 0;
        if (!last.active) host.log(VISE_LOG_INFO, GTA_MOD_NAME " receiving player data");
        last_send = now;
        last = output;
        // Compare only held values. Every event belongs to one frame, even on consecutive hits.
        last.events.clear();
    }
}

void close_link() {
    fag_rumble_stop();
    if (watchdog) {
        SetThreadpoolTimer(watchdog, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(watchdog, TRUE);
        CloseThreadpoolTimer(watchdog);
        watchdog = nullptr;
    }
    rest();
    while (stop_retries) retry_stop();
    frame.reset();
    if (udp != INVALID_SOCKET) closesocket(udp);
    udp = INVALID_SOCKET;
    WSACleanup();
    host = vise::Host{};
}
} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* api, vise_plugin_info_v1* info) {
    const vise::Host session(api);
    if (const auto err = session.check(); err != VISE_OK) return err;
    if (host) return VISE_ERR_ALREADY_REGISTERED;
    if (!session.has_capability("script_tick") || !api->unregister_tick)
        return VISE_ERR_NOT_SUPPORTED;
    if (const auto err = vise::fill_info(info, GTA_MOD_NAME, GTA_MOD_VERSION, "KinkyRaven");
        err != VISE_OK) return err;

    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return VISE_ERR_UNAVAILABLE;
    udp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    u_long nonblocking = 1;
    watchdog = CreateThreadpoolTimer(check_stall, nullptr, nullptr);
    if (udp == INVALID_SOCKET || ioctlsocket(udp, FIONBIO, &nonblocking) || !watchdog) {
        close_link();
        return VISE_ERR_UNAVAILABLE;
    }
    host = session;
    if (const auto err = host.register_tick(on_tick, nullptr, &tick); err != VISE_OK) {
        close_link();
        return err;
    }
    FILETIME immediately{};
    fag_rumble_start();
    SetThreadpoolTimer(watchdog, &immediately, 50, 0);
    host.log(VISE_LOG_INFO, GTA_MOD_NAME " ready");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* api) {
    if (!host || host.get() != api) return;
    host.unregister_tick(tick);
    close_link();
}
