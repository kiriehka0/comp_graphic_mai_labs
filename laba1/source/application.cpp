#include "application.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace application {
namespace {
using graphics::internal::context;

struct Vertex { glm::vec3 position; };
struct Buffer {
    VkBuffer handle{};
    VmaAllocation allocation{};
    void* mapped{};
};
Buffer vertices, indices;
uint32_t indexCount{};
VkPipelineLayout layout{};
VkPipeline pipeline{};
VkShaderModule vertexShader{}, fragmentShader{};

float yaw = 0, pitch = 0, fieldOfView = 42;

void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed (" + std::to_string(result) + ")");
}

void createBuffer(Buffer& buffer, VkDeviceSize bytes, VkBufferUsageFlags usage) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = bytes;
    info.usage = usage;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO;
    alloc.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
    VmaAllocationInfo mapping{};
    check(vmaCreateBuffer(context.allocator, &info, &alloc, &buffer.handle,
                          &buffer.allocation, &mapping), "vmaCreateBuffer");
    buffer.mapped = mapping.pMappedData;
}

void upload(const Buffer& buffer, const void* data, size_t bytes) {
    std::memcpy(buffer.mapped, data, bytes);
    check(vmaFlushAllocation(context.allocator, buffer.allocation, 0, bytes), "vmaFlushAllocation");
}

void createMesh() {
    constexpr int rings = 8, sectors = 12;
    std::vector<Vertex> v;
    std::vector<uint16_t> ix;
    auto add = [&](glm::vec3 p) { v.push_back({p}); };
    auto ringIndex = [](int ring, int sector) {
        return static_cast<uint16_t>(1 + ring * sectors + sector % sectors);
    };
    add({0, 1, 0});
    for (int r = 0; r < rings; ++r) {
        float theta = glm::pi<float>() * (r + 1) / (rings + 1);
        for (int s = 0; s < sectors; ++s) {
            float phi = glm::two_pi<float>() * s / sectors;
            add({std::sin(theta)*std::cos(phi), std::cos(theta), std::sin(theta)*std::sin(phi)});
        }
    }
    uint16_t south = static_cast<uint16_t>(v.size());
    add({0, -1, 0});
    for (int s = 0; s < sectors; ++s) {
        ix.insert(ix.end(), {0, ringIndex(0,s+1), ringIndex(0,s)});
        for (int r = 0; r < rings-1; ++r) {
            auto a = ringIndex(r,s), b = ringIndex(r,s+1);
            auto c = ringIndex(r+1,s), d = ringIndex(r+1,s+1);
            ix.insert(ix.end(), {a,b,c, b,d,c});
        }
        ix.insert(ix.end(), {ringIndex(rings-1,s), ringIndex(rings-1,s+1), south});
    }
    indexCount = static_cast<uint32_t>(ix.size());
    createBuffer(vertices, v.size()*sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    upload(vertices, v.data(), v.size()*sizeof(Vertex));
    createBuffer(indices, ix.size()*sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    upload(indices, ix.data(), ix.size()*sizeof(uint16_t));
}

void createPipeline() {
    const uint32_t vs[] = {
#include "sphere_vert.inc"
    };
    const uint32_t fs[] = {
#include "sphere_frag.inc"
    };
    auto module = [](const uint32_t* words, size_t bytes, VkShaderModule& out) {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = bytes;
        info.pCode = words;
        check(vkCreateShaderModule(context.device, &info, nullptr, &out), "shader module");
    };
    module(vs, sizeof(vs), vertexShader);
    module(fs, sizeof(fs), fragmentShader);
    VkPipelineShaderStageCreateInfo stages[] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vertexShader, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fragmentShader, "main", nullptr}
    };
    VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex,position)}
    };
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = 1;
    input.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.lineWidth = 1;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState attachment{};
    attachment.colorWriteMask = 0xf;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = 1;
    blend.pAttachments = &attachment;
    VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;

    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkPushConstantRange transform{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4)};
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &transform;
    check(vkCreatePipelineLayout(context.device, &layoutInfo, nullptr, &layout), "pipeline layout");
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &samples;
    info.pDepthStencilState = &depth;
    info.pColorBlendState = &blend;
    info.pDynamicState = &dynamic;
    info.layout = layout;
    info.renderPass = context.render_pass;
    check(vkCreateGraphicsPipelines(context.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline), "graphics pipeline");
}

} 

bool initialize() {
    try {
        createMesh();
        createPipeline();
        return true;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        shutdown();
        return false;
    }
}

void shutdown() {
    vkDeviceWaitIdle(context.device);
    vkDestroyPipeline(context.device, pipeline, nullptr);
    vkDestroyPipelineLayout(context.device, layout, nullptr);
    vkDestroyShaderModule(context.device, vertexShader, nullptr);
    vkDestroyShaderModule(context.device, fragmentShader, nullptr);
    auto destroy = [](Buffer& b) {
        if (b.handle) vmaDestroyBuffer(context.allocator, b.handle, b.allocation);
    };
    destroy(indices);
    destroy(vertices);
}

void update(double) {
    ImGui::SetNextWindowPos({12,12}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Sphere | Variant 5", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::TextUnformatted("98 vertices, 192 triangles");
    ImGui::TextUnformatted("Drag to rotate. Scroll to zoom.");
    ImGui::End();
    const auto& io = ImGui::GetIO();
    if (!io.WantCaptureMouse) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            yaw += io.MouseDelta.x * 0.01f;
            pitch += io.MouseDelta.y * 0.01f;
        }
        fieldOfView = glm::clamp(fieldOfView - io.MouseWheel * 3.f, 22.f, 80.f);
    }
}

void render(const graphics::internal::FrameData& fd) {
    auto cmd = fd.command_buffer;
    const auto extent = context.swapchain_extent;
    float aspect = float(extent.width) / float(extent.height);
    glm::mat4 proj = glm::perspective(glm::radians(fieldOfView), aspect, 0.1f, 50.f);
    proj[1][1] *= -1;
    auto view = glm::lookAt(glm::vec3(0,0,4.f), glm::vec3(0), glm::vec3(0,1,0));
    auto model = glm::rotate(glm::mat4(1), pitch, {1,0,0});
    model = glm::rotate(model, yaw, {0,1,0});
    const glm::mat4 mvp = proj * view * model;

    check(vkResetCommandBuffer(cmd, 0), "reset command buffer");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &begin), "begin command buffer");
    VkClearValue clears[2]{};
    clears[0].color = {{0.025f, 0.04f, 0.065f, 1.f}};
    clears[1].depthStencil = {1.f, 0};
    VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    pass.renderPass = context.render_pass;
    pass.framebuffer = fd.framebuffer;
    pass.renderArea.extent = extent;
    pass.clearValueCount = 2;
    pass.pClearValues = clears;
    vkCmdBeginRenderPass(cmd, &pass, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport viewport{0,0,float(extent.width),float(extent.height),0,1};
    VkRect2D scissor{{0,0},extent};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    VkDeviceSize offset{};
    vkCmdBindVertexBuffers(cmd, 0, 1, &vertices.handle, &offset);
    vkCmdBindIndexBuffer(cmd, indices.handle, 0, VK_INDEX_TYPE_UINT16);
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(mvp), &mvp);
    vkCmdDrawIndexed(cmd, indexCount, 1, 0, 0, 0);
    vkCmdEndRenderPass(cmd);
    check(vkEndCommandBuffer(cmd), "end command buffer");
}
} // namespace application
