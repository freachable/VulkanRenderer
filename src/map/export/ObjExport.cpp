// p1_008 (GitHub #12): OBJ export, see ObjExport.hpp.
#include "ObjExport.hpp"

#include <fstream>
#include <stdexcept>

namespace
{
	glm::vec3 toObjSpace(glm::vec3 p)
	{
		return { p.x, p.z, -p.y };
	}

	// sRGB, since viewers show OBJ vertex colors as is.
	glm::vec3 linearToSrgb(glm::vec3 c)
	{
		return glm::pow(glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)), glm::vec3(1.0f / 2.2f));
	}

	void writeGroup(std::ofstream& obj, char const* name, char const* material, MapMesh const& mesh, size_t& vertexOffset)
	{
		obj << "o " << name << "\nusemtl " << material << "\n";
		for (MapMeshVertex const& v : mesh.vertices)
		{
			glm::vec3 const p = toObjSpace(v.position);
			glm::vec3 const c = linearToSrgb(v.color);
			obj << "v " << p.x << ' ' << p.y << ' ' << p.z << ' ' << c.r << ' ' << c.g << ' ' << c.b << '\n';
		}
		for (MapMeshVertex const& v : mesh.vertices)
		{
			glm::vec3 const n = toObjSpace(v.normal);
			obj << "vn " << n.x << ' ' << n.y << ' ' << n.z << '\n';
		}
		for (MapMeshVertex const& v : mesh.vertices)
		{
			obj << "vt " << v.uv.x << ' ' << 1.0f - v.uv.y << '\n';  // OBJ's v grows upwards.
		}
		for (size_t k = 0; k + 2 < mesh.indices.size(); k += 3)
		{
			obj << 'f';
			for (size_t i = 0; i < 3; i++)
			{
				size_t const index = vertexOffset + mesh.indices[k + i] + 1;
				obj << ' ' << index << '/' << index << '/' << index;
			}
			obj << '\n';
		}
		vertexOffset += mesh.vertices.size();
	}
}

void writeMapObj(std::filesystem::path const& objPath, MapData const& map, MapMesh const& terrain, MapMesh const& buildings)
{
	std::filesystem::path const directory = objPath.has_parent_path() ? objPath.parent_path() : std::filesystem::path(".");
	std::filesystem::create_directories(directory);

	std::filesystem::path mtlPath = objPath;
	mtlPath.replace_extension(".mtl");
	std::filesystem::path const albedoName = objPath.stem().string() + "_albedo" + map.albedoPath.extension().string();
	std::filesystem::copy_file(map.albedoPath, directory / albedoName, std::filesystem::copy_options::overwrite_existing);

	std::ofstream mtl(mtlPath);
	mtl << "newmtl terrain\nKd 1 1 1\nmap_Kd " << albedoName.string() << "\n\n"
	    << "newmtl building\nKd 0.75 0.75 0.75\n";

	std::ofstream obj(objPath);
	if (!obj || !mtl)
	{
		throw std::runtime_error("failed to write " + objPath.string());
	}
	obj << "# " << map.name << ", exported by MapCheck. Y-up: OBJ (x, y, z) = world (x, z, -y).\n"
	    << "mtllib " << mtlPath.filename().string() << '\n';

	size_t vertexOffset = 0;
	writeGroup(obj, "terrain", "terrain", terrain, vertexOffset);
	writeGroup(obj, "buildings", "building", buildings, vertexOffset);
}
