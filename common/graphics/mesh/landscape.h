#pragma once

#include <Tempest/Device>
#include <Tempest/Matrix4x4>
#include <Tempest/UniformBuffer>

#include "graphics/visualobjects.h"
#include "graphics/mesh/submesh/staticmesh.h"

class PackedMesh;

class Landscape final {
  public:
    Landscape(VisualObjects& visual, const PackedMesh& wmesh);

  private:
    using Item = VisualObjects::Item;

    struct Block {
      Item mesh;
      };

    StaticMesh             mesh;
    std::vector<Block>     blocks;
    Tempest::StorageBuffer meshletDesc;
  };
