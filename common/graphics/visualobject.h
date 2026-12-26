#pragma once

#include "drawbuckets.h"
#include "drawcommands.h"
#include "instancestorage.h"

struct VisualObject {
  struct MorphAnim {
    size_t   id        = 0;
    uint64_t timeStart = 0;
    uint64_t timeUntil = 0;
    float    intensity = 0;
    };

  bool isEmpty() const { return cmdId == uint16_t(-1); }

  Tempest::Matrix4x4  pos;
  InstanceStorage::Id objInstance;
  InstanceStorage::Id objMorphAnim;

  DrawCommands::Type type    = DrawCommands::Type::Landscape;
  uint32_t           iboOff  = 0;
  uint32_t           iboLen  = 0;
  uint32_t           animPtr = 0;
  DrawBuckets::Id    bucketId;
  uint16_t           cmdId     = uint16_t(-1);
  uint32_t           clusterId = 0;
  uint64_t           timeShift = 0;

  Material::AlphaFunc   alpha = Material::Solid;
  MorphAnim             morphAnim[Resources::MAX_MORPH_LAYERS];
  zenkit::AnimationType wind          = zenkit::AnimationType::NONE;
  float                 windIntensity = 0;
  float                 fatness       = 0;
  bool                  isGhost       = false;
  mutable uint32_t      rtInstanceId  = uint32_t( - 1);

  };
