// Standalone Quest shadow precomputation. One short-lived Vulkan compute
// device shares the GPU with the GLES renderer. No OpenXR binding is changed.
#include "hearth_query.h"
#include "hearth_basis.h"
#include <algorithm>
#include <android/log.h>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vulkan/vulkan.h>

extern "C" const unsigned char stillfield_bank[], stillfield_bank_end[],
    stillfield_timber[], stillfield_timber_end[];
namespace still {
namespace {
constexpr uint32_t shaderCode[] =
#include "hearth_query.inc"
    ;
using Clock = std::chrono::steady_clock;
constexpr const char *tag = "StillfieldRay";
struct Unavailable {
  int line;
  int result;
};
#define OK(expr)                                                               \
  do {                                                                         \
    VkResult res = (expr);                                                     \
    if (res != VK_SUCCESS)                                                     \
      throw Unavailable{__LINE__, int(res)};                                   \
  } while (0)
#define need(x)                                                                \
  do {                                                                         \
    if (!(x))                                                                  \
      throw Unavailable{__LINE__, 0};                                          \
  } while (0)
#define FN(n)                                                                  \
  auto n = (PFN_##n)vkGetDeviceProcAddr(dev, #n);                              \
  need(n)

struct Probe {
  float pos[4], normal[4];
};
struct Geometry {
  std::vector<Probe> vertices;
  std::vector<uint32_t> indices;
  void read(const unsigned char *src, const unsigned char *end) {
    size_t bytes = uintptr_t(end) - uintptr_t(src);
    need(bytes >= 8);
    uint32_t nv, ni;
    memcpy(&nv, src, 4);
    memcpy(&ni, src + 4, 4);
    need(nv && nv + vertices.size() <= 65536 && ni && ni <= 650000 &&
         ni % 3 == 0);
    need(8 + nv * 48 + ni * 4 == bytes);
    uint32_t first = vertices.size();
    for (uint32_t i = 0; i < nv; ++i) {
      Probe v{};
      memcpy(v.pos, src + 8 + i * 48, 12);
      memcpy(v.normal, src + 20 + i * 48, 12);
      vertices.push_back(v);
    }
    for (uint32_t i = 0; i < ni; ++i) {
      uint32_t j;
      memcpy(&j, src + 8 + nv * 48 + i * 4, 4);
      need(j < nv);
      indices.push_back(first + j);
    }
  }
};
struct Buffer {
  VkBuffer b{};
  VkDeviceMemory m{};
  VkDeviceAddress addr{};
  void *p = nullptr;
};
struct Session {
  VkInstance vk{};
  VkDevice dev{};
  VkPhysicalDeviceMemoryProperties mem{};
  VkCommandPool pool{};
  VkDescriptorSetLayout layout{};
  VkDescriptorPool desc{};
  VkPipelineLayout pipeLayout{};
  VkPipeline pipe{};
  VkShaderModule shader{};
  VkAccelerationStructureKHR aset[2]{};
  PFN_vkDestroyAccelerationStructureKHR destroyAS = nullptr;
  std::array<Buffer, 9> storage{};
  size_t used = 0;
  ~Session() {
    if (dev) {
      vkDeviceWaitIdle(dev);
      if (pool)
        vkDestroyCommandPool(dev, pool, nullptr);
      if (pipe)
        vkDestroyPipeline(dev, pipe, nullptr);
      if (shader)
        vkDestroyShaderModule(dev, shader, nullptr);
      if (pipeLayout)
        vkDestroyPipelineLayout(dev, pipeLayout, nullptr);
      if (desc)
        vkDestroyDescriptorPool(dev, desc, nullptr);
      if (layout)
        vkDestroyDescriptorSetLayout(dev, layout, nullptr);
      for (int i = 1; i >= 0; i--)
        if (aset[i] && destroyAS)
          destroyAS(dev, aset[i], nullptr);
      for (auto &s : storage) {
        if (s.p)
          vkUnmapMemory(dev, s.m);
        if (s.b)
          vkDestroyBuffer(dev, s.b, nullptr);
        if (s.m)
          vkFreeMemory(dev, s.m, nullptr);
      }
      vkDestroyDevice(dev, nullptr);
    }
    if (vk)
      vkDestroyInstance(vk, nullptr);
  }
  Buffer &allocBuffer(size_t bytes, VkBufferUsageFlags usage, bool host = false,
                      const void *input = nullptr) {
    need(used < storage.size() && bytes > 0);
    auto &buff = storage[used++];
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = bytes;
    bi.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    OK(vkCreateBuffer(dev, &bi, nullptr, &buff.b));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(dev, buff.b, &req);
    VkMemoryPropertyFlags f = host ? (VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
                                   : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    uint32_t ix = 0;
    for (; ix < mem.memoryTypeCount; ix++)
      if ((req.memoryTypeBits & (1u << ix)) &&
          (mem.memoryTypes[ix].propertyFlags & f) == f)
        break;
    need(ix < mem.memoryTypeCount);
    VkMemoryAllocateFlagsInfo flags{
        VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
    flags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &flags,
                            req.size, ix};
    OK(vkAllocateMemory(dev, &ai, nullptr, &buff.m));
    OK(vkBindBufferMemory(dev, buff.b, buff.m, 0));
    if (host) {
      OK(vkMapMemory(dev, buff.m, 0, bytes, 0, &buff.p));
      if (input)
        memcpy(buff.p, input, bytes);
    }
    auto get = (PFN_vkGetBufferDeviceAddress)vkGetDeviceProcAddr(
        dev, "vkGetBufferDeviceAddress");
    need(get);
    VkBufferDeviceAddressInfo di{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
                                 nullptr, buff.b};
    buff.addr = get(dev, &di);
    need(buff.addr);
    return buff;
  }
  void run(const Geometry &mesh, HearthQuery::Bytes &basis,
           const std::atomic<bool> &cancel) {
    using namespace std;
    auto started = Clock::now();
    if (cancel.load())
      return;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    OK(vkCreateInstance(&ci, nullptr, &vk));
    uint32_t count = 0;
    OK(vkEnumeratePhysicalDevices(vk, &count, nullptr));
    need(count);
    vector<VkPhysicalDevice> phys(count);
    OK(vkEnumeratePhysicalDevices(vk, &count, phys.data()));
    auto gpu = phys[0];
    VkPhysicalDeviceAccelerationStructurePropertiesKHR asprop{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 prop{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &asprop};
    vkGetPhysicalDeviceProperties2(gpu, &prop);
    vkGetPhysicalDeviceMemoryProperties(gpu, &mem);
    VkPhysicalDeviceRayQueryFeaturesKHR rq{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR,
        &rq};
    VkPhysicalDeviceBufferDeviceAddressFeatures addr{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES, &as};
    VkPhysicalDeviceFeatures2 features{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &addr};
    vkGetPhysicalDeviceFeatures2(gpu, &features);
    need(prop.properties.apiVersion >= VK_API_VERSION_1_2 && rq.rayQuery &&
         as.accelerationStructure && addr.bufferDeviceAddress);
    const char *ext[] = {"VK_KHR_ray_query", "VK_KHR_acceleration_structure",
                         "VK_KHR_deferred_host_operations"};
    OK(vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, nullptr));
    vector<VkExtensionProperties> ex(count);
    OK(vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, ex.data()));
    for (auto name : ext)
      need(any_of(ex.begin(), ex.end(),
                  [&](auto &e) { return !strcmp(e.extensionName, name); }));
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
    vector<VkQueueFamilyProperties> qs(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, qs.data());
    uint32_t ix = 0;
    while (ix < count && !(qs[ix].queueFlags & VK_QUEUE_COMPUTE_BIT))
      ix++;
    need(ix < count);
    float prio = .20f;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = ix;
    qi.queueCount = 1;
    qi.pQueuePriorities = &prio;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &addr};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qi;
    dci.enabledExtensionCount = 3;
    dci.ppEnabledExtensionNames = ext;
    OK(vkCreateDevice(gpu, &dci, nullptr, &dev));
    VkQueue q;
    vkGetDeviceQueue(dev, ix, 0, &q);
    FN(vkCreateAccelerationStructureKHR);
    destroyAS = (PFN_vkDestroyAccelerationStructureKHR)vkGetDeviceProcAddr(
        dev, "vkDestroyAccelerationStructureKHR");
    need(destroyAS);
    FN(vkGetAccelerationStructureDeviceAddressKHR);
    FN(vkGetAccelerationStructureBuildSizesKHR);
    FN(vkCmdBuildAccelerationStructuresKHR);
    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pc.queueFamilyIndex = ix;
    pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    OK(vkCreateCommandPool(dev, &pc, nullptr, &pool));
    VkCommandBufferAllocateInfo ai{
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool,
        VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer cmd;
    OK(vkAllocateCommandBuffers(dev, &ai, &cmd));
    auto start = [&]() {
      OK(vkResetCommandBuffer(cmd, 0));
      VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      OK(vkBeginCommandBuffer(cmd, &b));
    };
    auto submit = [&]() {
      OK(vkEndCommandBuffer(cmd));
      VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
      si.commandBufferCount = 1;
      si.pCommandBuffers = &cmd;
      OK(vkQueueSubmit(q, 1, &si, VK_NULL_HANDLE));
      OK(vkQueueWaitIdle(q));
    };
    if (cancel.load())
      return;
    uint32_t nv = mesh.vertices.size(), ni = mesh.indices.size();
    auto input =
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    auto &vert = allocBuffer(nv * sizeof(Probe),
                             input | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true,
                             mesh.vertices.data());
    auto &ids = allocBuffer(ni * 4, input, true, mesh.indices.data());
    auto build = [&](int level, VkAccelerationStructureGeometryKHR &g,
                     uint32_t num) {
      VkAccelerationStructureBuildGeometryInfoKHR info{
          VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
      info.type = level ? VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR
                        : VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
      info.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
      info.geometryCount = 1;
      info.pGeometries = &g;
      info.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
      VkAccelerationStructureBuildSizesInfoKHR size{
          VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
      vkGetAccelerationStructureBuildSizesKHR(
          dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &info, &num,
          &size);
      auto &accel =
          allocBuffer(size.accelerationStructureSize,
                      VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR);
      auto align = asprop.minAccelerationStructureScratchOffsetAlignment;
      need(align);
      auto &scratch = allocBuffer(size.buildScratchSize + align,
                                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
      VkAccelerationStructureCreateInfoKHR ci{
          VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
      ci.type = info.type;
      ci.buffer = accel.b;
      ci.size = size.accelerationStructureSize;
      OK(vkCreateAccelerationStructureKHR(dev, &ci, nullptr, &aset[level]));
      info.dstAccelerationStructure = aset[level];
      info.scratchData.deviceAddress =
          ((scratch.addr + align - 1) / align) * align;
      VkAccelerationStructureBuildRangeInfoKHR range{num, 0, 0, 0};
      const auto *rp = &range;
      start();
      vkCmdBuildAccelerationStructuresKHR(cmd, 1, &info, &rp);
      VkMemoryBarrier bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
      bar.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
      bar.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
      vkCmdPipelineBarrier(
          cmd, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
          VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR |
              VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
          0, 1, &bar, 0, nullptr, 0, nullptr);
      submit();
    };
    VkAccelerationStructureGeometryKHR g{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    auto &tri = g.geometry.triangles;
    tri.sType =
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    tri.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    tri.vertexData.deviceAddress = vert.addr;
    tri.vertexStride = sizeof(Probe);
    tri.maxVertex = nv - 1;
    tri.indexType = VK_INDEX_TYPE_UINT32;
    tri.indexData.deviceAddress = ids.addr;
    build(0, g, ni / 3);
    if (cancel.load())
      return;
    VkAccelerationStructureDeviceAddressInfoKHR adi{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR,
        nullptr, aset[0]};
    VkAccelerationStructureInstanceKHR inst{};
    for (int a = 0; a < 3; a++)
      inst.transform.matrix[a][a] = 1;
    inst.mask = 255;
    inst.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
    inst.accelerationStructureReference =
        vkGetAccelerationStructureDeviceAddressKHR(dev, &adi);
    need(inst.accelerationStructureReference);
    auto &instances = allocBuffer(sizeof(inst), input, true, &inst);
    VkAccelerationStructureGeometryKHR top{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    top.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    top.geometry.instances.sType =
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    top.geometry.instances.data.deviceAddress = instances.addr;
    build(1, top, 1);
    if (cancel.load())
      return;
    VkDescriptorSetLayoutBinding bindings[3] = {
        {0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1,
         VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT,
         nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT,
         nullptr}};
    VkDescriptorSetLayoutCreateInfo dl{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.bindingCount = 3;
    dl.pBindings = bindings;
    OK(vkCreateDescriptorSetLayout(dev, &dl, nullptr, &layout));
    VkDescriptorPoolSize sizes[2] = {{bindings[0].descriptorType, 1},
                                     {bindings[1].descriptorType, 2}};
    VkDescriptorPoolCreateInfo dp{
        VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets = 1;
    dp.poolSizeCount = 2;
    dp.pPoolSizes = sizes;
    OK(vkCreateDescriptorPool(dev, &dp, nullptr, &desc));
    VkDescriptorSetAllocateInfo alloc{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, desc, 1,
        &layout};
    VkDescriptorSet set;
    OK(vkAllocateDescriptorSets(dev, &alloc, &set));
    constexpr int cells = HearthQuery::width * HearthQuery::height;
    auto &out =
        allocBuffer(cells * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    VkDescriptorBufferInfo bufinfo{out.b, 0, VK_WHOLE_SIZE},
        probeInfo{vert.b, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSetAccelerationStructureKHR acc{
        VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR,
        nullptr, 1, aset + 1};
    VkWriteDescriptorSet update[3] = {};
    for (int i = 0; i < 3; ++i) {
      auto &w = update[i];
      w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      w.dstSet = set;
      w.dstBinding = i;
      w.descriptorCount = 1;
      w.descriptorType = bindings[i].descriptorType;
    }
    update[0].pNext = &acc;
    update[1].pBufferInfo = &bufinfo;
    update[2].pBufferInfo = &probeInfo;
    vkUpdateDescriptorSets(dev, 3, update, 0, nullptr);
    VkShaderModuleCreateInfo mod{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mod.codeSize = sizeof(shaderCode);
    mod.pCode = shaderCode;
    OK(vkCreateShaderModule(dev, &mod, nullptr, &shader));
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, 6 * 16};
    VkPipelineLayoutCreateInfo pl{
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &layout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    OK(vkCreatePipelineLayout(dev, &pl, nullptr, &pipeLayout));
    VkComputePipelineCreateInfo cp{
        VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cp.layout = pipeLayout;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = shader;
    cp.stage.pName = "main";
    OK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cp, nullptr, &pipe));

    basis.resize(cells * 8);
    for (int layer = 0; layer < 2; layer++)
      for (int k = 0; k < 4; k++) {
        if (cancel.load())
          return;
        const auto &p = HearthBasis::source[4 * layer + k];
        float light[6][4] = {{p[0], p[1], p[2], float(nv)}};
        for (int j = 0; j < 5; j++)
          memcpy(light[j+1], HearthBasis::offset[j], sizeof(float)*3);
        start();
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout,
                                0, 1, &set, 0, nullptr);
        vkCmdPushConstants(cmd, pipeLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           sizeof(light), light);
        vkCmdDispatch(cmd, HearthQuery::width / 8, HearthQuery::height / 8, 1);
        VkMemoryBarrier bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        bar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        bar.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &bar, 0, nullptr,
                             0, nullptr);
        submit();
        auto *texels = static_cast<uint32_t *>(out.p);
        size_t lit = 0, covered = 0;
        for (int i = 0; i < cells; i++) {
          need(texels[i] <= 255);
          basis[(layer * cells + i) * 4 + k] = uint8_t(texels[i]);
          if (i < 65536) {
            lit += texels[i] > 128;
            covered += texels[i] < 128;
          }
        }
        if(lit<=64||covered<=64)__android_log_print(ANDROID_LOG_WARN,tag,"region %d/%d lit %zu dark %zu",layer,k,lit,covered);
        need(lit>64 && covered>64);
        // Keep individual queue submissions short on a waking headset.
        if (!cancel.load())
          this_thread::sleep_for(chrono::milliseconds(4));
      }
    __android_log_print(
        ANDROID_LOG_INFO, tag,
        "8 area light regions traced against %u triangles, %.0f ms background",
        ni / 3,
        chrono::duration<double, milli>(Clock::now() - started).count());
  }
};
#undef need
#undef OK
#undef FN
} // namespace

void HearthQuery::start() noexcept {
  stop();
  cancel.store(false);
  try {
    worker = std::thread([this] {
      try {
        Geometry mesh;
        mesh.read(stillfield_bank, stillfield_bank_end);
        mesh.read(stillfield_timber, stillfield_timber_end);
        {
          Session scene;
          scene.run(mesh, basis, cancel);
        }
        if (!cancel.load() && basis.size() == width * height * 8)
          ready.store(true, std::memory_order_release);
      } catch (const Unavailable &e) {
        __android_log_print(ANDROID_LOG_INFO, tag,
                            "Fallback at %d, Vulkan result %d", e.line,
                            e.result);
      } catch (...) {
        __android_log_print(ANDROID_LOG_WARN, tag,
                            "Fallback after unavailable shadow allocation");
      }
    });
  } catch (...) {
    __android_log_print(ANDROID_LOG_INFO, tag,
                        "Shadow task unavailable, using baked visibility");
  }
}
void HearthQuery::stop() noexcept {
  cancel.store(true);
  if (worker.joinable())
    worker.join();
  ready.store(false, std::memory_order_release);
  basis.clear();
}
} // namespace still
