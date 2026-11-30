#include "KernelDecomposition.h"

#include "host_timer.h"

A2Task2SolutionKernelDecomposition::A2Task2SolutionKernelDecomposition(AppResources& app, uint workGroupSize): app(app),
    workGroupSize(workGroupSize) {
}

void A2Task2SolutionKernelDecomposition::prepare(const std::vector<uint>& input) {
    workSize = input.size();

    // Descriptor & Pipeline Layout
    Cmn::addStorage(bindings, 0);
    Cmn::addStorage(bindings, 1);
    Cmn::createDescriptorSetLayout(app.device, bindings, descriptorSetLayout);
    vk::PushConstantRange pcr(vk::ShaderStageFlagBits::eCompute, 0, sizeof(PushStruct));
    vk::PipelineLayoutCreateInfo pipInfo(vk::PipelineLayoutCreateFlags(), 1U, &descriptorSetLayout, 1U, &pcr);
    pipelineLayout = app.device.createPipelineLayout(pipInfo);

    // Specialization constant for workgroup size
    std::array<vk::SpecializationMapEntry, 1> specEntries = std::array<vk::SpecializationMapEntry, 1>{
            {{0U, 0U, sizeof(workGroupSize)}},
        };
    std::array<uint32_t, 1> specValues = {workGroupSize}; //for workgroup sizes
    vk::SpecializationInfo specInfo = vk::SpecializationInfo(CAST(specEntries), specEntries.data(),
                                    CAST(specValues) * sizeof(int), specValues.data());

    // Local PPS Pipeline
    Cmn::createShader(app.device, cShaderLocalPPS, workingDir + "build/shaders/A2Task2KernelDecomposition.comp.spv");
    Cmn::createPipeline(app.device, pipelineLocalPPS, pipelineLayout, specInfo, cShaderLocalPPS);

    // Local PPS Offset Pipeline
    Cmn::createShader(app.device, cShaderLocalPPSOffset,
                      workingDir + "build/shaders/A2Task2KernelDecompositionOffset.comp.spv");
    Cmn::createPipeline(app.device, pipelineLocalPPSOffset, pipelineLayout, specInfo, cShaderLocalPPSOffset);

    // ### create buffers, get their index in the task.buffers[] array ###
    using BFlag = vk::BufferUsageFlagBits;
    auto makeDLocalBuffer = [ this ](vk::BufferUsageFlags usage, vk::DeviceSize size, std::string name) -> Buffer {
        Buffer b;
        createBuffer(app.pDevice, app.device, size, usage, vk::MemoryPropertyFlagBits::eDeviceLocal, name, b.buf,
                     b.mem);
        return b;
    };

    inoutBuffers.push_back(makeDLocalBuffer(BFlag::eTransferDst | BFlag::eTransferSrc | BFlag::eStorageBuffer,
                                            input.size() * sizeof(uint32_t), "buffer_inout_0"));

    fillDeviceWithStagingBuffer(app.pDevice, app.device, app.transferCommandPool, app.transferQueue, inoutBuffers[0],
                                input);

    // TO DO create additional buffers (by pushing into inoutBuffers) and descriptors (by pushing into descriptorSets)
    // You need to create an appropriately-sized DescriptorPool first
    descriptorSets.clear();
    levelSizes.clear();

    const uint elemsPerGroup = 2 * workGroupSize;
    levelSizes.push_back(workSize);
    while (levelSizes.back() > elemsPerGroup)
        levelSizes.push_back((levelSizes.back() + elemsPerGroup - 1) / elemsPerGroup);
    const uint numLevels = static_cast<uint>(levelSizes.size());

    for (uint i = 1; i <= numLevels; i++) {
        uint elems = (i < numLevels) ? levelSizes[i] : 1;
        inoutBuffers.push_back(makeDLocalBuffer(BFlag::eTransferDst | BFlag::eTransferSrc | BFlag::eStorageBuffer,
                                                elems * sizeof(uint32_t), "buffer_inout_" + std::to_string(i)));
    }

    Cmn::createDescriptorPool(app.device, bindings, descriptorPool, numLevels);
    descriptorSets.resize(numLevels);
    for (uint i = 0; i < numLevels; i++) {
        Cmn::allocateDescriptorSet(app.device, descriptorSets[i], descriptorPool, descriptorSetLayout);
        Cmn::bindBuffers(app.device, inoutBuffers[i].buf, descriptorSets[i], 0);
        Cmn::bindBuffers(app.device, inoutBuffers[i + 1].buf, descriptorSets[i], 1);
    }
}

void A2Task2SolutionKernelDecomposition::compute() {
    vk::CommandBufferAllocateInfo allocInfo(
        app.computeCommandPool, vk::CommandBufferLevel::ePrimary, 1U);
    vk::CommandBuffer cb = app.device.allocateCommandBuffers(allocInfo)[0];

    vk::CommandBufferBeginInfo beginInfo(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);

    cb.begin(beginInfo);

    // TODO: Implement efficient version of scan
    // Make sure that the local prefix sum works before you start experimenting with large arrays
    const uint elemsPerGroup = 2 * workGroupSize;
    const int numLevels = static_cast<int>(levelSizes.size());

    auto record = [&](int level) {
        cb.bindDescriptorSets(vk::PipelineBindPoint::eCompute, pipelineLayout, 0U, 1U,
                              &descriptorSets[level], 0U, nullptr);
        PushStruct pc;
        pc.size = levelSizes[level];
        cb.pushConstants(pipelineLayout, vk::ShaderStageFlagBits::eCompute, 0U, sizeof(PushStruct), &pc);
        cb.dispatch((levelSizes[level] + elemsPerGroup - 1) / elemsPerGroup, 1, 1);
        cb.pipelineBarrier(
                vk::PipelineStageFlagBits::eComputeShader,
                vk::PipelineStageFlagBits::eComputeShader,
                vk::DependencyFlags(),
                {vk::MemoryBarrier(vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eShaderRead)},
                {},
                {});
    };

    cb.bindPipeline(vk::PipelineBindPoint::eCompute, pipelineLocalPPS);
    for (int i = 0; i < numLevels; i++)
        record(i);

    cb.bindPipeline(vk::PipelineBindPoint::eCompute, pipelineLocalPPSOffset);
    for (int i = numLevels - 2; i >= 0; i--)
        record(i);

    cb.end();

    vk::SubmitInfo submitInfo = vk::SubmitInfo(0, nullptr, nullptr, 1, &cb);

    HostTimer timer;

    app.computeQueue.submit({submitInfo});
    app.device.waitIdle();

    mstime = timer.elapsed() * 1000;

    app.device.freeCommandBuffers(app.computeCommandPool, 1U, &cb);
}

std::vector<uint> A2Task2SolutionKernelDecomposition::result() const {
    std::vector<uint> result(workSize, 0);
    fillHostWithStagingBuffer(app.pDevice, app.device, app.transferCommandPool, app.transferQueue, inoutBuffers[0],
                              result);
    return result;
}


void A2Task2SolutionKernelDecomposition::cleanup() {

    app.device.destroyDescriptorPool(descriptorPool);

    app.device.destroyPipeline(pipelineLocalPPSOffset);
    app.device.destroyShaderModule(cShaderLocalPPSOffset);

    app.device.destroyPipeline(pipelineLocalPPS);
    app.device.destroyShaderModule(cShaderLocalPPS);

    app.device.destroyPipelineLayout(pipelineLayout);
    app.device.destroyDescriptorSetLayout(descriptorSetLayout);
    bindings.clear();

    auto Bclean = [&](Buffer& b) {
        app.device.destroyBuffer(b.buf);
        app.device.freeMemory(b.mem);
    };

    for (auto inoutBuffer: inoutBuffers) {
        Bclean(inoutBuffer);
    }

    inoutBuffers.clear();
}
