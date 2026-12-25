#include "nrddenoiser.h"

#include <Tempest/Log>

#include "nrdtempest.h"

NrdDenoiser::NrdDenoiser() {
  const nrd::DenoiserDesc denoiser = {diffuseId, nrd::Denoiser::RELAX_DIFFUSE};

  nrd::InstanceCreationDesc desc = {};
  desc.denoisers    = &denoiser;
  desc.denoisersNum = 1;
  nrd::RelaxSettings relaxSettings = {};
  relaxSettings.enableAntiFirefly             = true;
  relaxSettings.diffuseMaxAccumulatedFrameNum = 60;//larger numbers reduce noise for static objects
  relaxSettings.diffusePrepassBlurRadius      = 1;//smaller radius to reduce blurring
  relaxSettings.atrousIterationNum            = 4;
  relaxSettings.checkerboardMode              = nrd::CheckerboardMode::BLACK;
  const auto status = nrd::CreateInstance(desc, instance);
  if(status!=nrd::Result::SUCCESS) {
    Tempest::Log::e("NRD creation failed ", int(status));
    return;
    }
  try {
    auto&       device = Resources::device();
    const auto& info   = *nrd::GetInstanceDesc(*instance);

    if(info.constantBufferMaxDataSize > sizeof(Constants))
      throw std::runtime_error("NRD constant buffer too small");
    pipelines.reserve(info.pipelinesNum);

    for(uint32_t i=0; i<info.pipelinesNum; ++i) {
      const auto& spirv = info.pipelines[i].computeShaderSPIRV;

      auto shader = NrdTempest::makeShader(device, spirv);
      pipelines.push_back(device.pipeline(shader));
      }

    if(nrd::SetDenoiserSettings(*instance, diffuseId, &relaxSettings) != nrd::Result::SUCCESS)
      throw std::runtime_error("NRD RELAX settings rejected");
    }
  catch(const std::exception& e) {
    nrd::DestroyInstance(*instance);
    instance = nullptr;
    pipelines.clear();
    Tempest::Log::e("NRD initialization failed: ", e.what());
    return;
    }
  Tempest::Log::i("NRD pipelines = ", nrd::GetInstanceDesc(*instance)->pipelinesNum);
  }

NrdDenoiser::~NrdDenoiser() {
  if(instance != nullptr)
    nrd::DestroyInstance(*instance);
  }

static Tempest::TextureFormat toTempest(nrd::Format f) {
  switch(f) {
  case nrd::Format::R8_UNORM:
    return Tempest::R8;
  case nrd::Format::RGBA8_UNORM:
    return Tempest::RGBA8;
  case nrd::Format::RGBA16_SFLOAT:
    return Tempest::RGBA16F;
  case nrd::Format::R32_SFLOAT:
    return Tempest::R32F;
  default:
    throw std::runtime_error("Unsupported RELAX_DIFFUSE texture format");
    }
  }

void NrdDenoiser::resize(uint32_t width, uint32_t height) {
  if(!instance || !width || !height)
    return;
  auto&       device = Resources::device();
  const auto& info   = *nrd::GetInstanceDesc(*instance);
  auto allocate = [&](auto& pool, const nrd::TextureDesc* desc, uint32_t count) {
    for(auto& image : pool)
      Resources::recycle(std::move(image));
    pool.resize(count);
    for(uint32_t i=0; i<count; ++i) {
      const uint32_t d = desc[i].downsampleFactor;
      pool[i]          = device.image2d(toTempest(desc[i].format), (width + d - 1) / d, (height + d - 1) / d);
      }
    };
  allocate(permanentPool, info.permanentPool, info.permanentPoolSize);
  allocate(transientPool, info.transientPool, info.transientPoolSize);
  Resources::recycle(std::move(result));
  result = device.image2d(Tempest::RGBA16F, width, height);
  resetHistory();
  }

bool NrdDenoiser::denoise(Tempest::Encoder<Tempest::CommandBuffer>& cmd, const Tempest::Attachment& frame,
                          const Tempest::StorageImage& normalRoughness, const Tempest::StorageImage& viewZ,
                          const Tempest::StorageImage& motionVectors, const Tempest::Matrix4x4& sceneView,
                          const Tempest::Matrix4x4& sceneProj, uint8_t fId) {
  if(!instance || fId>=Resources::MaxFramesInFlight || frame.isEmpty() || frame.size()!=viewZ.size() ||
     frame.size()!=normalRoughness.size() || frame.size()!=motionVectors.size() || frame.w()>65535 || frame.h()>65535) {
    return false;
    }
  if(result.size() != frame.size())
    resize(frame.w(), frame.h());

  nrd::CommonSettings settings = {};
  settings.resourceSize[0] = settings.rectSize[0] = uint16_t(frame.w());
  settings.resourceSize[1] = settings.rectSize[1] = uint16_t(frame.h());
  settings.isMotionVectorInWorldSpace = true;
  settings.frameIndex                 = frameIndex;
  settings.motionVectorScale[2]       = 1.0f;
  std::memcpy(settings.worldToViewMatrix, sceneView.data(), sizeof(float) * 16);
  std::memcpy(settings.viewToClipMatrix, sceneProj.data(), sizeof(float) * 16);

  for(int i = 0; i < 4; ++i)
    settings.worldToViewMatrix[i * 4 + 1] *= -1.f;

  const auto& prev = frameIndex == 0 ? settings : prevSettings;
  std::memcpy(settings.worldToViewMatrixPrev, prev.worldToViewMatrix, 16 * sizeof(float));
  std::memcpy(settings.viewToClipMatrixPrev, prev.viewToClipMatrix, 16 * sizeof(float));
  std::memcpy(settings.resourceSizePrev, prev.resourceSize, sizeof(settings.resourceSize));
  std::memcpy(settings.rectSizePrev, prev.rectSize, sizeof(settings.rectSize));

  if(frameIndex == 0)
    settings.accumulationMode = nrd::AccumulationMode::CLEAR_AND_RESTART;
  else
    settings.accumulationMode = nrd::AccumulationMode::CONTINUE;
  if(nrd::SetCommonSettings(*instance, settings) != nrd::Result::SUCCESS)
    return false;

  const nrd::DispatchDesc* passes = nullptr;
  uint32_t                 count  = 0;

  if(nrd::GetComputeDispatches(*instance, &diffuseId, 1, passes, count) != nrd::Result::SUCCESS || count == 0)
    return false;

  auto& buffers = constants[fId];
  while(buffers.size() < count)
    buffers.push_back(Resources::device().ubo(Constants{}));

  for(uint32_t i=0; i<count; ++i) {
    const auto& pass = passes[i];

    cmd.setDebugMarker(pass.name);
    cmd.setPipeline(pipelines[pass.pipelineIndex]);

    cmd.setBinding(0, Tempest::Sampler::nearest(Tempest::ClampMode::ClampToEdge));
    cmd.setBinding(1, Tempest::Sampler::bilinear(Tempest::ClampMode::ClampToEdge));
    if(pass.constantBufferDataSize!=0) {
      Constants data = {};
      std::memcpy(data.data(), pass.constantBufferData, pass.constantBufferDataSize);
      buffers[i].update(&data);
      cmd.setBinding(NrdTempest::constants, buffers[i]);
      }

    uint32_t input  = NrdTempest::inputBase;
    uint32_t output = NrdTempest::outputBase;
    for(uint32_t j=0; j<pass.resourcesNum; ++j) {
      const auto& resource = pass.resources[j];
      uint32_t    slot;

      if(resource.descriptorType == nrd::DescriptorType::TEXTURE)
        slot = input++;
      else
        slot = output++;

      switch(resource.type) {
      case nrd::ResourceType::IN_VIEWZ:
        cmd.setBinding(slot, viewZ);
        break;

      case nrd::ResourceType::IN_NORMAL_ROUGHNESS:
        cmd.setBinding(slot, normalRoughness);
        break;

      case nrd::ResourceType::IN_MV:
        cmd.setBinding(slot, motionVectors);
        break;

      case nrd::ResourceType::IN_DIFF_RADIANCE_HITDIST:
        cmd.setBinding(slot, frame);
        break;

      case nrd::ResourceType::PERMANENT_POOL:
        cmd.setBinding(slot, permanentPool[resource.indexInPool]);
        break;

      case nrd::ResourceType::TRANSIENT_POOL:
        cmd.setBinding(slot, transientPool[resource.indexInPool]);
        break;

      case nrd::ResourceType::OUT_DIFF_RADIANCE_HITDIST:
        cmd.setBinding(slot, result);
        break;
      default:
        throw std::runtime_error("Unsupported NRD resource");
        }
      }
    cmd.dispatch(pass.gridWidth, pass.gridHeight, 1);
    }

  prevSettings = settings;
  ++frameIndex;
  return true;
  }

void NrdDenoiser::resetHistory() {
  frameIndex = 0;
  }
