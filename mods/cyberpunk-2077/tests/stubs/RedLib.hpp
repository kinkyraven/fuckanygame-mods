#pragma once

namespace load_test {
inline void (*registerTypes)() = nullptr;
}

namespace Red {
struct TypeInfoRegistrar {
    static void RegisterDiscovered() { load_test::registerTypes(); }
};
}
