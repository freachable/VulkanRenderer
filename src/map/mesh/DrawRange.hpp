#pragma once

#include <cstdint>

// A run of indices (indexed draw) or vertices (non-indexed draw) in a buffer, drawn with one call.
struct DrawRange
{
	uint32_t first = 0;
	uint32_t count = 0;
};
