#include "landscape.h"

#include <Tempest/Log>
#include <cstddef>

using namespace Tempest;

Landscape::Mesh::Mesh(PackedMesh&& packed)
  :mesh(packed), meshletBounds(std::move(packed.meshletBounds)), bvhData(std::move(packed.bvhData)),
   bvhCLASRoot(std::move(packed.bvhCLASRoot)) {
  }

Landscape::Landscape(VisualObjects& visual, std::unique_ptr<Mesh> m)
  :data(std::move(m)) {
  auto& mesh = data->mesh;
  blocks.reserve(mesh.sub.size());
  for(auto& sub:mesh.sub) {
    auto  id       = uint32_t(sub.iboOffset/PackedMesh::MaxInd);
    auto& material = sub.material;

    if(material.alpha==Material::AdditiveLight || sub.iboLength==0) {
      continue;
      }

    Block b;
    b.mesh = visual.get(mesh, material, sub.iboOffset, sub.iboLength, &data->meshletBounds[id],
                        data->bvhData.data(),
                        data->bvhCLASRoot.data() + sub.bvhOffset, sub.bvhLength, DrawCommands::Landscape);
    b.mesh.setObjMatrix(Matrix4x4::mkIdentity());
    blocks.emplace_back(std::move(b));
    }
  }

auto Landscape::takeMesh() -> std::unique_ptr<Mesh> {
  blocks.clear();
  return std::move(data);
  }
