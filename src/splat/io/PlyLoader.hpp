#pragma once

#include "splat/SplatTypes.hpp"

#include <filesystem>
#include <vector>

// The up axis of a .ply file. The loader turns it into the world's Z-up.
enum class PlyUpAxis
{
	NegY, // COLMAP Y-down -> Z-up (default)
	PosY, // Y-up -> Z-up
	PosZ  // Z-up (identity)
};

struct PlyLoadOptions
{
	PlyUpAxis sourceUp = PlyUpAxis::NegY;
	float     scale    = 1.0f;
};

// Loads a binary 3DGS .ply: positions, rotations and SH turned to Z-up and scaled, opacity after the
// sigmoid, scale after exp, unit quaternions. Throws std::runtime_error on bad input.
std::vector<Gaussian> loadPly(std::filesystem::path const& path, PlyLoadOptions const& options = {});
