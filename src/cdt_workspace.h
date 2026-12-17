#pragma once

#include "deps.h"
#include <memory>

// Owned by one worker. The adapter starts each cap from fresh scratch state.
struct deps_cdt_workspace
{
    std::unique_ptr<unsigned char[]> retained;
    bool busy = false;
};
