#include "splat/io/PlyLoader.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>

namespace
{
	constexpr float kInvSqrt2 = 0.70710678118654752440f;

	enum class PlyScalarType
	{
		Int8,
		UInt8,
		Int16,
		UInt16,
		Int32,
		UInt32,
		Float32,
		Float64
	};

	struct PlyPropertyLayout
	{
		PlyScalarType type   = PlyScalarType::Float32;
		size_t        offset = 0;
	};

	PlyScalarType parseScalarType(std::string_view token)
	{
		if (token == "char" || token == "int8")     return PlyScalarType::Int8;
		if (token == "uchar" || token == "uint8")   return PlyScalarType::UInt8;
		if (token == "short" || token == "int16")   return PlyScalarType::Int16;
		if (token == "ushort" || token == "uint16") return PlyScalarType::UInt16;
		if (token == "int" || token == "int32")     return PlyScalarType::Int32;
		if (token == "uint" || token == "uint32")   return PlyScalarType::UInt32;
		if (token == "float" || token == "float32") return PlyScalarType::Float32;
		if (token == "double" || token == "float64")return PlyScalarType::Float64;
		throw std::runtime_error("Unsupported PLY scalar type: " + std::string(token));
	}

	size_t scalarTypeSize(PlyScalarType type)
	{
		switch (type)
		{
		case PlyScalarType::Int8:
		case PlyScalarType::UInt8:   return 1;
		case PlyScalarType::Int16:
		case PlyScalarType::UInt16:  return 2;
		case PlyScalarType::Int32:
		case PlyScalarType::UInt32:
		case PlyScalarType::Float32: return 4;
		case PlyScalarType::Float64: return 8;
		}
		return 0;
	}

	template <typename T>
	T readUnaligned(std::byte const* ptr)
	{
		T value{};
		std::memcpy(&value, ptr, sizeof(T));
		return value;
	}

	float readAsFloat(std::byte const* ptr, PlyScalarType type)
	{
		switch (type)
		{
		case PlyScalarType::Int8:    return static_cast<float>(readUnaligned<int8_t>(ptr));
		case PlyScalarType::UInt8:   return static_cast<float>(readUnaligned<uint8_t>(ptr));
		case PlyScalarType::Int16:   return static_cast<float>(readUnaligned<int16_t>(ptr));
		case PlyScalarType::UInt16:  return static_cast<float>(readUnaligned<uint16_t>(ptr));
		case PlyScalarType::Int32:   return static_cast<float>(readUnaligned<int32_t>(ptr));
		case PlyScalarType::UInt32:  return static_cast<float>(readUnaligned<uint32_t>(ptr));
		case PlyScalarType::Float32: return readUnaligned<float>(ptr);
		case PlyScalarType::Float64: return static_cast<float>(readUnaligned<double>(ptr));
		}
		return 0.0f;
	}

	// Hamilton product for (x, y, z, w) quaternions matching quatToMat3 in project.slang.
	glm::vec4 quatMul(glm::vec4 const& a, glm::vec4 const& b)
	{
		return glm::vec4(
			a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
			a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
			a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
			a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z
		);
	}

	glm::vec3 rotateDir(glm::vec3 const& d, splat::UpAxis sourceUp)
	{
		switch (sourceUp)
		{
		case splat::UpAxis::NegY: return glm::vec3(d.x, d.z, -d.y); // R_x(-90 deg)
		case splat::UpAxis::PosY: return glm::vec3(d.x, -d.z, d.y); // R_x(+90 deg)
		case splat::UpAxis::PosZ: return d;
		}
		return d;
	}

	glm::vec3 unrotateDir(glm::vec3 const& dPrime, splat::UpAxis sourceUp)
	{
		switch (sourceUp)
		{
		case splat::UpAxis::NegY: return glm::vec3(dPrime.x, -dPrime.z, dPrime.y); // R_x(+90 deg)
		case splat::UpAxis::PosY: return glm::vec3(dPrime.x, dPrime.z, -dPrime.y); // R_x(-90 deg)
		case splat::UpAxis::PosZ: return dPrime;
		}
		return dPrime;
	}

	// Evaluates all 15 SH basis functions (degrees 1..3) matching project.slang::evaluateSH.
	std::array<float, 15> evalSHBasis1to3(glm::vec3 const& dir)
	{
		constexpr float SH_C1   = 0.4886025119029199f;
		constexpr float SH_C2_0 = 1.0925484305920792f;
		constexpr float SH_C2_1 = -1.0925484305920792f;
		constexpr float SH_C2_2 = 0.31539156525252005f;
		constexpr float SH_C2_3 = -1.0925484305920792f;
		constexpr float SH_C2_4 = 0.5462742152960396f;
		constexpr float SH_C3_0 = -0.5900435899266435f;
		constexpr float SH_C3_1 = 2.890611442640554f;
		constexpr float SH_C3_2 = -0.4570457994644658f;
		constexpr float SH_C3_3 = 0.3731763325901154f;
		constexpr float SH_C3_4 = -0.4570457994644658f;
		constexpr float SH_C3_5 = 1.445305721320277f;
		constexpr float SH_C3_6 = -0.5900435899266435f;

		float const x = dir.x;
		float const y = dir.y;
		float const z = dir.z;
		float const xx = x * x;
		float const yy = y * y;
		float const zz = z * z;
		float const xy = x * y;
		float const yz = y * z;
		float const xz = x * z;

		return {
			// Degree 1 (0..2)
			-SH_C1 * y,
			 SH_C1 * z,
			-SH_C1 * x,
			// Degree 2 (3..7)
			SH_C2_0 * xy,
			SH_C2_1 * yz,
			SH_C2_2 * (2.0f * zz - xx - yy),
			SH_C2_3 * xz,
			SH_C2_4 * (xx - yy),
			// Degree 3 (8..14)
			SH_C3_0 * y * (3.0f * xx - yy),
			SH_C3_1 * xy * z,
			SH_C3_2 * y * (4.0f * zz - xx - yy),
			SH_C3_3 * z * (2.0f * zz - 3.0f * xx - 3.0f * yy),
			SH_C3_4 * x * (4.0f * zz - xx - yy),
			SH_C3_5 * z * (xx - yy),
			SH_C3_6 * x * (xx - 3.0f * yy)
		};
	}

	struct SHRotationMatrices
	{
		// M[newIdx][oldIdx] such that c'_new = M * c_old
		std::array<std::array<float, 15>, 15> m{};
	};

	// Solves A * X = B in-place for N x N matrix A and N x K RHS B (double precision for exactness).
	template <size_t N, size_t K>
	void solveLinear(std::array<std::array<double, N>, N> A, std::array<std::array<double, K>, N>& B)
	{
		for (size_t col = 0; col < N; ++col)
		{
			size_t pivot = col;
			double maxVal = std::abs(A[col][col]);
			for (size_t row = col + 1; row < N; ++row)
			{
				double const v = std::abs(A[row][col]);
				if (v > maxVal)
				{
					maxVal = v;
					pivot = row;
				}
			}
			if (pivot != col)
			{
				std::swap(A[col], A[pivot]);
				std::swap(B[col], B[pivot]);
			}

			double const invDiag = 1.0 / A[col][col];
			for (size_t j = col; j < N; ++j)
			{
				A[col][j] *= invDiag;
			}
			for (size_t j = 0; j < K; ++j)
			{
				B[col][j] *= invDiag;
			}

			for (size_t row = 0; row < N; ++row)
			{
				if (row == col)
				{
					continue;
				}
				double const factor = A[row][col];
				if (std::abs(factor) < 1e-15)
				{
					continue;
				}
				for (size_t j = col; j < N; ++j)
				{
					A[row][j] -= factor * A[col][j];
				}
				for (size_t j = 0; j < K; ++j)
				{
					B[row][j] -= factor * B[col][j];
				}
			}
		}
	}

	SHRotationMatrices buildSHRotationMatrix(splat::UpAxis sourceUp)
	{
		SHRotationMatrices result{};
		if (sourceUp == splat::UpAxis::PosZ)
		{
			for (size_t i = 0; i < 15; ++i)
			{
				result.m[i][i] = 1.0f;
			}
			return result;
		}

		// 64 Fibonacci-sphere unit directions -> solve normal equations (A^T A) M = A^T B.
		constexpr size_t N = 15;
		constexpr size_t K = 64;
		std::array<std::array<double, N>, N> AtA{};
		std::array<std::array<double, N>, N> AtB{};

		for (size_t k = 0; k < K; ++k)
		{
			double const t = static_cast<double>(k) + 0.5;
			double const phi = t * 2.39996322972865332; // golden angle
			double const z = 1.0 - 2.0 * (t / static_cast<double>(K));
			double const r = std::sqrt(std::max(0.0, 1.0 - z * z));
			glm::vec3 const dPrime = glm::normalize(glm::vec3(
				static_cast<float>(r * std::cos(phi)),
				static_cast<float>(r * std::sin(phi)),
				static_cast<float>(z)));
			glm::vec3 const dOrig = unrotateDir(dPrime, sourceUp);

			auto const basisPrime = evalSHBasis1to3(dPrime);
			auto const basisOrig  = evalSHBasis1to3(dOrig);
			for (size_t i = 0; i < N; ++i)
			{
				for (size_t j = 0; j < N; ++j)
				{
					AtA[i][j] += static_cast<double>(basisPrime[i]) * static_cast<double>(basisPrime[j]);
					AtB[i][j] += static_cast<double>(basisPrime[i]) * static_cast<double>(basisOrig[j]);
				}
			}
		}

		solveLinear<N, N>(AtA, AtB);

		for (size_t i = 0; i < N; ++i)
		{
			for (size_t j = 0; j < N; ++j)
			{
				double const v = AtB[i][j];
				result.m[i][j] = (std::abs(v) < 1e-6) ? 0.0f : static_cast<float>(v);
			}
		}
		return result;
	}

	SHRotationMatrices const& getSHRotationMatrix(splat::UpAxis sourceUp)
	{
		static SHRotationMatrices const negY = buildSHRotationMatrix(splat::UpAxis::NegY);
		static SHRotationMatrices const posY = buildSHRotationMatrix(splat::UpAxis::PosY);
		static SHRotationMatrices const posZ = buildSHRotationMatrix(splat::UpAxis::PosZ);

		switch (sourceUp)
		{
		case splat::UpAxis::NegY: return negY;
		case splat::UpAxis::PosY: return posY;
		case splat::UpAxis::PosZ: return posZ;
		}
		return posZ;
	}
}

namespace splat
{
	SplatBounds computeBounds(std::span<Gaussian const> gaussians)
	{
		if (gaussians.empty())
		{
			return {};
		}

		glm::vec3 minPt(std::numeric_limits<float>::max());
		glm::vec3 maxPt(std::numeric_limits<float>::lowest());

		for (Gaussian const& g : gaussians)
		{
			minPt = glm::min(minPt, g.center);
			maxPt = glm::max(maxPt, g.center);
		}

		return SplatBounds
		{
			.min   = minPt,
			.max   = maxPt,
			.valid = true
		};
	}

	LoadedSplatCloud loadPly(std::filesystem::path const& path, PlyLoadOptions const& options)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file.is_open())
		{
			throw std::runtime_error("Failed to open PLY file: " + path.string());
		}

		std::string line;
		if (!std::getline(file, line))
		{
			throw std::runtime_error("Empty PLY file: " + path.string());
		}
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line != "ply")
		{
			throw std::runtime_error("Invalid PLY magic header: " + path.string());
		}

		bool hasFormat = false;
		bool inVertexElement = false;
		bool seenVertexElement = false;
		size_t vertexCount = 0;
		size_t vertexStride = 0;
		std::unordered_map<std::string, PlyPropertyLayout> props;

		while (std::getline(file, line))
		{
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (line == "end_header")
			{
				break;
			}

			std::istringstream iss(line);
			std::string keyword;
			iss >> keyword;
			if (keyword.empty() || keyword == "comment" || keyword == "obj_info")
			{
				continue;
			}

			if (keyword == "format")
			{
				std::string fmt, version;
				iss >> fmt >> version;
				if (fmt != "binary_little_endian")
				{
					throw std::runtime_error("Unsupported PLY format (expected binary_little_endian): " + fmt);
				}
				hasFormat = true;
			}
			else if (keyword == "element")
			{
				std::string name;
				size_t count = 0;
				iss >> name >> count;
				if (name == "vertex")
				{
					if (seenVertexElement)
					{
						throw std::runtime_error("Duplicate vertex element in PLY: " + path.string());
					}
					seenVertexElement = true;
					inVertexElement = true;
					vertexCount = count;
				}
				else
				{
					inVertexElement = false;
				}
			}
			else if (keyword == "property")
			{
				if (!inVertexElement)
				{
					continue;
				}
				std::string typeToken, propName;
				iss >> typeToken;
				if (typeToken == "list")
				{
					throw std::runtime_error("List properties are not supported on PLY vertex elements");
				}
				iss >> propName;
				PlyScalarType const scalarType = parseScalarType(typeToken);
				props.emplace(std::move(propName), PlyPropertyLayout{ .type = scalarType, .offset = vertexStride });
				vertexStride += scalarTypeSize(scalarType);
			}
		}

		if (!hasFormat || !seenVertexElement)
		{
			throw std::runtime_error("Malformed PLY header: " + path.string());
		}

		auto requireProp = [&](std::string const& name) -> PlyPropertyLayout
		{
			auto const it = props.find(name);
			if (it == props.end())
			{
				throw std::runtime_error("Missing required PLY property '" + name + "' in " + path.string());
			}
			return it->second;
		};

		PlyPropertyLayout const px = requireProp("x");
		PlyPropertyLayout const py = requireProp("y");
		PlyPropertyLayout const pz = requireProp("z");

		PlyPropertyLayout const prot0 = requireProp("rot_0");
		PlyPropertyLayout const prot1 = requireProp("rot_1");
		PlyPropertyLayout const prot2 = requireProp("rot_2");
		PlyPropertyLayout const prot3 = requireProp("rot_3");

		PlyPropertyLayout const pscale0 = requireProp("scale_0");
		PlyPropertyLayout const pscale1 = requireProp("scale_1");
		PlyPropertyLayout const pscale2 = requireProp("scale_2");

		PlyPropertyLayout const pdc0 = requireProp("f_dc_0");
		PlyPropertyLayout const pdc1 = requireProp("f_dc_1");
		PlyPropertyLayout const pdc2 = requireProp("f_dc_2");

		bool opacityIsLinear = false;
		PlyPropertyLayout popacity{};
		if (auto const itLin = props.find("opacity_linear"); itLin != props.end())
		{
			opacityIsLinear = true;
			popacity = itLin->second;
		}
		else if (auto const itLogit = props.find("opacity"); itLogit != props.end())
		{
			opacityIsLinear = false;
			popacity = itLogit->second;
		}
		else
		{
			throw std::runtime_error("Missing required PLY property 'opacity' or 'opacity_linear' in " + path.string());
		}

		std::array<PlyPropertyLayout, 45> prest{};
		size_t restCount = 0;
		for (size_t i = 0; i < 45; ++i)
		{
			auto const it = props.find("f_rest_" + std::to_string(i));
			if (it == props.end())
			{
				break;
			}
			prest[i] = it->second;
			++restCount;
		}
		if (restCount % 3 != 0)
		{
			throw std::runtime_error("PLY f_rest count must be a multiple of 3, got " + std::to_string(restCount));
		}
		size_t const shPerChannel = restCount / 3;

		glm::vec4 const qConv = [&]() -> glm::vec4
		{
			switch (options.sourceUp)
			{
			case UpAxis::NegY: return glm::vec4(-kInvSqrt2, 0.0f, 0.0f, kInvSqrt2);
			case UpAxis::PosY: return glm::vec4(kInvSqrt2, 0.0f, 0.0f, kInvSqrt2);
			case UpAxis::PosZ: return glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
			}
			return glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		}();

		SHRotationMatrices const& shRot = getSHRotationMatrix(options.sourceUp);
		bool const rotateSH = (options.sourceUp != UpAxis::PosZ) && (shPerChannel > 0);

		LoadedSplatCloud cloud;
		cloud.gaussians.resize(vertexCount);

		constexpr size_t kChunkVertices = 65536;
		std::vector<std::byte> buffer(std::min(vertexCount, kChunkVertices) * vertexStride);

		size_t processed = 0;
		while (processed < vertexCount)
		{
			size_t const batch = std::min(kChunkVertices, vertexCount - processed);
			size_t const bytesToRead = batch * vertexStride;
			file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(bytesToRead));
			if (!file)
			{
				throw std::runtime_error("Unexpected EOF while reading PLY vertices: " + path.string());
			}

			for (size_t i = 0; i < batch; ++i)
			{
				std::byte const* v = buffer.data() + i * vertexStride;
				Gaussian& g = cloud.gaussians[processed + i];

				glm::vec3 const rawPos(
					readAsFloat(v + px.offset, px.type),
					readAsFloat(v + py.offset, py.type),
					readAsFloat(v + pz.offset, pz.type));
				g.center = rotateDir(rawPos, options.sourceUp) * options.scale;

				// PLY rot_0..3 = (w, x, y, z) -> SplatTypes (x, y, z, w)
				glm::vec4 qRaw(
					readAsFloat(v + prot1.offset, prot1.type),
					readAsFloat(v + prot2.offset, prot2.type),
					readAsFloat(v + prot3.offset, prot3.type),
					readAsFloat(v + prot0.offset, prot0.type));
				float const qLenSq = glm::dot(qRaw, qRaw);
				qRaw = (qLenSq > 1e-12f) ? (qRaw / std::sqrt(qLenSq)) : glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
				if (options.sourceUp != UpAxis::PosZ)
				{
					qRaw = glm::normalize(quatMul(qConv, qRaw));
				}
				g.rotation = qRaw;

				g.scale = glm::vec3(
					std::exp(readAsFloat(v + pscale0.offset, pscale0.type)),
					std::exp(readAsFloat(v + pscale1.offset, pscale1.type)),
					std::exp(readAsFloat(v + pscale2.offset, pscale2.type))) * options.scale;

				float const rawOp = readAsFloat(v + popacity.offset, popacity.type);
				g.opacity = opacityIsLinear
					? std::clamp(rawOp, 0.0f, 1.0f)
					: (1.0f / (1.0f + std::exp(-rawOp)));

				g.f_dc = glm::vec3(
					readAsFloat(v + pdc0.offset, pdc0.type),
					readAsFloat(v + pdc1.offset, pdc1.type),
					readAsFloat(v + pdc2.offset, pdc2.type));

				if (shPerChannel > 0)
				{
					if (!rotateSH)
					{
						for (size_t c = 0; c < shPerChannel; ++c)
						{
							g.f_rest[c * 3 + 0] = readAsFloat(v + prest[0 * shPerChannel + c].offset, prest[0 * shPerChannel + c].type);
							g.f_rest[c * 3 + 1] = readAsFloat(v + prest[1 * shPerChannel + c].offset, prest[1 * shPerChannel + c].type);
							g.f_rest[c * 3 + 2] = readAsFloat(v + prest[2 * shPerChannel + c].offset, prest[2 * shPerChannel + c].type);
						}
					}
					else
					{
						std::array<float, 15> rIn{};
						std::array<float, 15> gIn{};
						std::array<float, 15> bIn{};
						for (size_t c = 0; c < shPerChannel; ++c)
						{
							rIn[c] = readAsFloat(v + prest[0 * shPerChannel + c].offset, prest[0 * shPerChannel + c].type);
							gIn[c] = readAsFloat(v + prest[1 * shPerChannel + c].offset, prest[1 * shPerChannel + c].type);
							bIn[c] = readAsFloat(v + prest[2 * shPerChannel + c].offset, prest[2 * shPerChannel + c].type);
						}
						for (size_t row = 0; row < shPerChannel; ++row)
						{
							float rOut = 0.0f;
							float gOut = 0.0f;
							float bOut = 0.0f;
							for (size_t col = 0; col < shPerChannel; ++col)
							{
								float const w = shRot.m[row][col];
								if (w != 0.0f)
								{
									rOut += w * rIn[col];
									gOut += w * gIn[col];
									bOut += w * bIn[col];
								}
							}
							g.f_rest[row * 3 + 0] = rOut;
							g.f_rest[row * 3 + 1] = gOut;
							g.f_rest[row * 3 + 2] = bOut;
						}
					}
				}
			}

			processed += batch;
		}

		cloud.bounds = computeBounds(cloud.gaussians);
		return cloud;
	}
}
