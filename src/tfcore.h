#pragma once
#include <QtGlobal>
#include <cerrno>
#include <concepts>
#include <cstdio>
#include <cstring>
#include <type_traits>


namespace Tf {

// Calls the func again while it fails with one of the Errors
template <int... Errors, std::invocable Func>
    requires std::signed_integral<std::invoke_result_t<Func>>
inline auto retryOn(Func &&func)
{
    std::invoke_result_t<Func> ret;
    do {
        errno = 0;
        ret = func();
    } while (ret < 0 && ((errno == Errors) || ...));
    return ret;
}

}  // namespace Tf


#ifdef Q_OS_UNIX
#include "tfcore_unix.h"
#endif
#ifdef Q_OS_WIN
#include "tfcore_win.h"
#endif
