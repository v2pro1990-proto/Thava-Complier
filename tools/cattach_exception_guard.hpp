#pragma once

#include <exception>
#include <utility>

namespace thava {

// Use inside an extern "C", noexcept DLL export imported with --cpp-guard.
template <class Function>
int cppGuard(Function&& function) noexcept {
    try {
        std::forward<Function>(function)();
        return 0;
    } catch (const std::exception&) {
        return 1;
    } catch (...) {
        return 2;
    }
}

} // namespace thava
