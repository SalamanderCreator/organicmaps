#pragma once

// XCSoar types shared by the .cpp files of libs/flight; not to be included outside this library.

#include "Engine/GlideSolvers/GlidePolar.hpp"

#include <optional>
#include <string_view>

namespace flight
{
// An XCSoar built-in polar flown at its reference mass, as XCSoar's PlaneGlue::Synchronize() sets it up.
std::optional<GlidePolar> MakeGlidePolar(std::string_view polarName);
}  // namespace flight
