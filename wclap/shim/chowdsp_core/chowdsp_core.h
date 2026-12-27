/*
    chowdsp_core for WebAssembly: the original's header, and moodycamel's atomicops.h, which chowdsp_dsp_data_structures needs and
    which takes the semaphores of POSIX only if it sees __unix__.
*/

#pragma once

#include_next <chowdsp_core/chowdsp_core.h>

#include <cassert>
#include <cerrno>
#include <ctime>
#include <semaphore.h>
#include <type_traits>

#ifndef __unix__
#define __unix__ 1
#include "../../../modules/chowdsp_utils/modules/dsp/chowdsp_dsp_data_structures/third_party/moodycamel/atomicops.h"
#undef __unix__
#endif
