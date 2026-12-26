#pragma once

#include <NRD.h>
#include <Tempest/ComputePipeline>
#include <array>
#include <vector>

#include "resources.h"

class NrdDenoiser {
  public:
    NrdDenoiser();
    ~NrdDenoiser();

    NrdDenoiser(const NrdDenoiser&)            = delete;
    NrdDenoiser& operator=(const NrdDenoiser&) = delete;

    bool isValid() const { return instance!=nullptr; }
    uint32_t frameId() const { return frameIndex; }

    bool denoise(Tempest::Encoder<Tempest::CommandBuffer>& cmd, const Tempest::Attachment& frame,
                 const Tempest::StorageImage& normalRoughness, const Tempest::StorageImage& viewZ,
                 const Tempest::StorageImage& motionVectors, const Tempest::Matrix4x4& sceneView,
                 const Tempest::Matrix4x4& sceneProj, uint8_t fId);
    const Tempest::StorageImage& output() const { return result; }
    void resetHistory();

  private:
    void resize(uint32_t width, uint32_t height);
    using Constants = std::array<uint8_t, 768>;

    std::vector<Tempest::StorageImage> permanentPool;
    std::vector<Tempest::StorageImage> transientPool;

    std::vector<Tempest::UniformBuffer<Constants>> constants[Resources::MaxFramesInFlight];

    Tempest::StorageImage            result;
    static constexpr nrd::Identifier diffuseId = 1;

    nrd::Instance*                        instance = nullptr;
    std::vector<Tempest::ComputePipeline> pipelines;

    uint32_t            frameIndex   = 0;
    nrd::CommonSettings prevSettings = {};
  };
