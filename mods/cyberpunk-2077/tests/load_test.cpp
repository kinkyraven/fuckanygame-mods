#include "Natives.hpp"
#include "tests/check.hpp"
#include <RED4ext/RED4ext.hpp>
#include <RedLib.hpp>

#include <stdexcept>
#include <string>

extern "C" bool RED4EXT_CALL Main(RED4ext::v1::PluginHandle, RED4ext::v1::EMainReason,
                                 const RED4ext::v1::Sdk*);

namespace {
std::string calls;
bool failStart = false;
bool scriptsAccepted = true;
bool failInfo = false;
bool failRegister = false;
bool failError = false;
bool bridgeRunning = false;

void record(std::string_view call) {
    if (!calls.empty()) calls += ',';
    calls += call;
}

void clear() {
    calls.clear();
    failStart = failInfo = failRegister = failError = bridgeRunning = false;
    scriptsAccepted = true;
}

bool add(RED4ext::v1::PluginHandle, const wchar_t*) {
    record("add");
    return scriptsAccepted;
}

void info(RED4ext::v1::PluginHandle, const char*) {
    record("info");
    if (failInfo) throw std::runtime_error("logger");
}

void error(RED4ext::v1::PluginHandle, const char*) {
    record("error");
    if (failError) throw std::runtime_error("logger");
}

void registerTypes() {
    record("register");
    if (failRegister) throw std::runtime_error("partially registered");
}

RED4ext::v1::Scripts scripts{.Add = add};
RED4ext::v1::Logger logger{.Info = info, .Error = error};
RED4ext::v1::Sdk sdk{.logger = &logger, .scripts = &scripts};

bool load() {
    return Main(GetModuleHandleW(nullptr), RED4ext::v1::EMainReason::Load, &sdk);
}

void missing_sdk() {
    clear();
    CHECK(!Main(GetModuleHandleW(nullptr), RED4ext::v1::EMainReason::Load, nullptr));
    CHECK(calls.empty());
}

void worker_failure_precedes_publication() {
    clear(); failStart = true;
    CHECK(!load());
    CHECK_EQ(calls, "start,stop,error");
    CHECK(!bridgeRunning);
}

void rejected_scripts_stop_bridge() {
    clear(); scriptsAccepted = false;
    CHECK(!load());
    CHECK_EQ(calls, "start,add,stop");
    CHECK(!bridgeRunning);
}

void logging_failure_precedes_publication() {
    clear(); failInfo = failError = true;
    CHECK(!load());
    CHECK_EQ(calls, "start,add,info,stop,error");
    CHECK(!bridgeRunning);
}

void partial_publication_retains_module() {
    clear(); failRegister = true;
    CHECK(load());
    CHECK_EQ(calls, "start,add,info,register,stop,error");
    CHECK(!bridgeRunning);
    CHECK(Main(GetModuleHandleW(nullptr), RED4ext::v1::EMainReason::Unload, &sdk));
}

void successful_load_and_unload() {
    clear();
    CHECK(load());
    CHECK_EQ(calls, "start,add,info,register");
    CHECK(bridgeRunning);
    CHECK(Main(GetModuleHandleW(nullptr), RED4ext::v1::EMainReason::Unload, &sdk));
    CHECK_EQ(calls, "start,add,info,register,stop");
    CHECK(!bridgeRunning);
}
}

namespace sexmods {
void startBridge(RED4ext::v1::PluginHandle, const RED4ext::v1::Sdk*) {
    record("start");
    if (failStart) throw std::runtime_error("thread creation");
    bridgeRunning = true;
}

void stopBridge() noexcept {
    record("stop");
    bridgeRunning = false;
}
}

int main() {
    load_test::registerTypes = registerTypes;
    RUN(missing_sdk); RUN(worker_failure_precedes_publication); RUN(rejected_scripts_stop_bridge);
    RUN(logging_failure_precedes_publication); RUN(partial_publication_retains_module);
    RUN(successful_load_and_unload);
    return check::report("cyberpunk_load");
}
