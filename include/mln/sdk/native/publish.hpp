#pragma once

#include "mln/sdk/native/export.hpp"

#ifdef PUBLISH
#undef PUBLISH
#endif
#define PUBLISH(module, name, ReturnType, ...)                                                     \
    static ReturnType name(__VA_ARGS__);                                                           \
    namespace {                                                                                    \
        using name##_mln_trampoline = ::Mln::Sdk::Native::Export::Trampoline<&name>;               \
        const ::Mln::Sdk::Native::Export::Registration name##_mln_registration{                    \
            #module, ::Mln::Sdk::Native::Symbol{#name, 1, &name##_mln_trampoline::invoke,          \
                                                &name##_mln_trampoline::signature}};               \
    }                                                                                              \
    static ReturnType name(__VA_ARGS__)
