#pragma once

#include <NRD.h>
#include <Tempest/Device>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

// OpenGothic + NRD 4.18.1, RELAX_DIFFUSE, embedded SPIR-V.
// Use these same bindings in cmd.setBinding() when recording a dispatch.
namespace NrdTempest {
  inline constexpr uint32_t samplerBase = 0;  // 0, 1
  inline constexpr uint32_t constants   = 2;
  inline constexpr uint32_t outputBase  = 3;  // storage images
  inline constexpr uint32_t inputBase   = 16; // sampled images

  inline Tempest::Shader makeShader(Tempest::Device& device, const nrd::ComputeShaderDesc& shader) {
    const auto offsets = nrd::GetLibraryDesc()->spirvBindingOffsets;
    if(offsets.samplerOffset!=samplerBase || offsets.constantBufferOffset!=constants ||
       offsets.storageTextureAndBufferOffset!=outputBase || offsets.textureOffset!=20)
      throw std::runtime_error("Unexpected NRD SPIR-V register offsets");

    if(!shader.bytecode || shader.size<20 || shader.size%4!=0 || shader.size>SIZE_MAX)
      throw std::runtime_error("Missing or invalid NRD SPIR-V");

    // NRD owns the original bytecode. Patch a local copy before Tempest reflects it.
    std::vector<uint32_t> words(size_t(shader.size)/4);
    std::memcpy(words.data(), shader.bytecode, size_t(shader.size));
    if(words[0]!=0x07230203u)
      throw std::runtime_error("Invalid SPIR-V magic");

    // SPIR-V module header is 5 words. OpDecorate carries target, decoration, value.
    constexpr uint32_t opDecorate = 71, binding = 33, descriptorSet = 34;
    uint32_t used = 0;
    for(size_t i=5; i<words.size(); ) {
      const auto count = words[i]>>16;
      const auto op    = words[i]&0xffffu;
      if(count==0 || count>words.size()-i)
        throw std::runtime_error("Malformed SPIR-V instruction");

      if(op==opDecorate && count==4) {
        const auto decoration = words[i+2];
        auto& value = words[i+3];
        if(decoration==descriptorSet) {
          value = 0;
          }
        if(decoration==binding) {
          if(value>=offsets.textureOffset)
            value = inputBase + (value-offsets.textureOffset);
          else if(value>=inputBase)
            throw std::runtime_error("NRD output overlaps the input range");
          if(value>=Tempest::MaxBindings || value>=32 || (used & (1u<<value))!=0)
            throw std::runtime_error("Invalid or duplicate Tempest binding");
          used |= 1u<<value;
          }
        }
      i += count;
      }
    return device.shader(words.data(), words.size()*sizeof(uint32_t));
    }
  }
