#include "application.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <memory>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "../third_party/stb_image.h"
#include <stdexcept>
#include <string>
#include <vector>

namespace application {
namespace {
using graphics::internal::context;

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

// Такую же структуру читают оба шейдера. mat4 и vec4 совпадают с раскладкой std140.
struct alignas(16) SceneData {
    glm::mat4 viewProjection;
    glm::mat4 lightViewProjection;
    glm::vec4 cameraPosition;
    glm::vec4 lightDirection;  // XYZ — единичный вектор от поверхности к свету.
    glm::vec4 light;           // RGB — цвет, W — интенсивность.
    glm::vec4 ambient;         // RGB — цвет, W — интенсивность.
    glm::vec4 specular;        // RGB — цвет блика, W — показатель степени.
};
static_assert(offsetof(SceneData, cameraPosition) == 128);
static_assert(offsetof(SceneData, specular) == 192);
static_assert(sizeof(SceneData) == 208);

struct Buffer {
    VkBuffer handle{};
    VmaAllocation allocation{};
    void* mapped{};
};
Buffer vertices, indices, sceneBuffer;
VkDescriptorSetLayout sceneLayout{};
VkDescriptorPool scenePool{};
VkDescriptorSet sceneSet{};
uint32_t indexCount{};
VkPipelineLayout layout{};
VkPipeline pipeline{}, shadowPipeline{};
VkShaderModule vertexShader{}, fragmentShader{}, shadowShader{};

struct Settings {
    glm::vec3 cameraPosition{0.f, 1.65f, 5.4f};
    float cameraYaw = 0.f;
    float cameraPitch = -18.f;
    float cameraRoll = 0.f;
    float fieldOfView = 42.f;

    float lightYaw = -45.f;
    float lightElevation = 48.f;
    glm::vec3 lightColor{1.f};
    float lightIntensity = 1.f;
    glm::vec3 ambientColor{1.f};
    float ambientIntensity = 0.27f;

    glm::vec3 specularColor{0.16f};
    float shininess = 48.f;

    float shadowExtent = 4.5f;
    float depthBias = 1.25f;
    float depthBiasSlope = 2.5f;
};

Settings settings;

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

#include "upload.inl"
#include "texture.inl"
#include "shadow.inl"

void createMesh() {
    constexpr int rings = 8, sectors = 12;
    std::vector<Vertex> meshVertices;
    std::vector<uint16_t> meshIndices;
    const auto ringIndex = [](int ring, int sector) {
        return static_cast<uint16_t>(ring * (sectors + 1) + sector);
    };
    // На видимой стороне помещаем больше ширины фото, сохраняя U=0 и U=1 на шве.
    const auto textureU = [](float longitude) {
        return longitude - 0.145f * std::sin(glm::two_pi<float>() * longitude);
    };
    // На шве одна позиция имеет две записи: U=0 и U=1.
    for (int ring = 0; ring < rings; ++ring) {
        const float v = float(ring + 1) / (rings + 1);
        const float theta = glm::pi<float>() * v;
        for (int sector = 0; sector <= sectors; ++sector) {
            const float u = textureU(float(sector) / sectors);
            // Центр фото (U=0.5) смотрит на начальную камеру со стороны +Z.
            const float phi = glm::two_pi<float>() * float(sector % sectors) / sectors
                              - glm::half_pi<float>();
            const glm::vec3 position{
                std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi)
            };
            meshVertices.push_back({position, glm::normalize(position), {u, v}});
        }
    }
    for (int sector = 0; sector < sectors; ++sector) {
        // Широта полюса фиксирована. U берётся посередине своего сектора.
        const float u = textureU((float(sector) + 0.5f) / sectors);
        const auto north = static_cast<uint16_t>(meshVertices.size());
        meshVertices.push_back({{0, 1, 0}, {0, 1, 0}, {u, 0}});
        const auto south = static_cast<uint16_t>(meshVertices.size());
        meshVertices.push_back({{0, -1, 0}, {0, -1, 0}, {u, 1}});
        meshIndices.insert(meshIndices.end(), {north, ringIndex(0, sector + 1), ringIndex(0, sector)});
        for (int ring = 0; ring < rings - 1; ++ring) {
            const auto a = ringIndex(ring, sector);
            const auto b = ringIndex(ring, sector + 1);
            const auto c = ringIndex(ring + 1, sector);
            const auto d = ringIndex(ring + 1, sector + 1);
            meshIndices.insert(meshIndices.end(), {a, b, c, b, d, c});
        }
        meshIndices.insert(meshIndices.end(), {
            ringIndex(rings - 1, sector), ringIndex(rings - 1, sector + 1), south
        });
    }
    // Пол лежит под сферой. Последние шесть индексов образуют два треугольника.
    const auto floor = static_cast<uint16_t>(meshVertices.size());
    meshVertices.insert(meshVertices.end(), {
        {{-4, -1.1f, -4}, {0, 1, 0}, {0, 0}},
        {{ 4, -1.1f, -4}, {0, 1, 0}, {1, 0}},
        {{-4, -1.1f,  4}, {0, 1, 0}, {0, 1}},
        {{ 4, -1.1f,  4}, {0, 1, 0}, {1, 1}}
    });
    meshIndices.insert(meshIndices.end(), {
        floor, uint16_t(floor + 2), uint16_t(floor + 1),
        uint16_t(floor + 1), uint16_t(floor + 2), uint16_t(floor + 3)
    });
    indexCount = static_cast<uint32_t>(meshIndices.size());
    uploadGeometry(vertices, meshVertices.data(), meshVertices.size() * sizeof(Vertex),
                   VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT);
    uploadGeometry(indices, meshIndices.data(), meshIndices.size() * sizeof(uint16_t),
                   VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_ACCESS_INDEX_READ_BIT);
}

void createSceneDescriptor() {
    createBuffer(sceneBuffer, sizeof(SceneData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);

    const VkDescriptorSetLayoutBinding bindings[] = {
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1,
         VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}
    };
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setInfo.bindingCount = 3;
    setInfo.pBindings = bindings;
    check(vkCreateDescriptorSetLayout(context.device, &setInfo, nullptr, &sceneLayout), "scene layout");

    const VkDescriptorPoolSize sizes[] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2}
    };
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = sizes;
    check(vkCreateDescriptorPool(context.device, &poolInfo, nullptr, &scenePool), "scene pool");

    VkDescriptorSetAllocateInfo allocation{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocation.descriptorPool = scenePool;
    allocation.descriptorSetCount = 1;
    allocation.pSetLayouts = &sceneLayout;
    check(vkAllocateDescriptorSets(context.device, &allocation, &sceneSet), "scene set");

    VkDescriptorBufferInfo bufferInfo{sceneBuffer.handle, 0, sizeof(SceneData)};
    VkDescriptorImageInfo imageInfo{albedoTexture.sampler, albedoTexture.view,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo shadowInfo{shadowMap.sampler, shadowMap.view,
                                     VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet writes[3]{};
    for (auto& write : writes) {
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = sceneSet;
        write.descriptorCount = 1;
    }
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    writes[0].pBufferInfo = &bufferInfo;
    writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[1].pImageInfo = &imageInfo;
    writes[2].dstBinding = 2;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[2].pImageInfo = &shadowInfo;
    vkUpdateDescriptorSets(context.device, 3, writes, 0, nullptr);
}

void createPipeline() {
    const uint32_t vs[] = {
#include "sphere_vert.inc"
    };
    const uint32_t fs[] = {
#include "sphere_frag.inc"
    };
    const uint32_t shadowWords[] = {
#include "sphere_shadow.inc"
    };
    auto module = [](const uint32_t* words, size_t bytes, VkShaderModule& out) {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = bytes;
        info.pCode = words;
        check(vkCreateShaderModule(context.device, &info, nullptr, &out), "shader module");
    };
    module(vs, sizeof(vs), vertexShader);
    module(fs, sizeof(fs), fragmentShader);
    module(shadowWords, sizeof(shadowWords), shadowShader);
    VkPipelineShaderStageCreateInfo stages[] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vertexShader, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fragmentShader, "main", nullptr}
    };
    VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)}
    };
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = 3;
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
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &sceneLayout;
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

    // У карты теней только вершинный шейдер, depth attachment и динамический depth bias.
    stages[0].module = shadowShader;
    info.stageCount = 1;
    input.vertexAttributeDescriptionCount = 1;
    raster.depthBiasEnable = VK_TRUE;
    blend.attachmentCount = 0;
    blend.pAttachments = nullptr;
    VkDynamicState shadowStates[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS};
    dynamic.dynamicStateCount = 3;
    dynamic.pDynamicStates = shadowStates;
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.depthAttachmentFormat = shadowFormat;
    info.pNext = &rendering;
    info.renderPass = VK_NULL_HANDLE;
    check(vkCreateGraphicsPipelines(context.device, VK_NULL_HANDLE, 1, &info, nullptr, &shadowPipeline),
          "shadow pipeline");
}

} // namespace

bool initialize(const std::filesystem::path& texturePath) {
    try {
        createMesh();
        createTexture(texturePath);
        createShadowMap();
        createSceneDescriptor();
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
    vkDestroyPipeline(context.device, shadowPipeline, nullptr);
    vkDestroyPipelineLayout(context.device, layout, nullptr);
    vkDestroyShaderModule(context.device, vertexShader, nullptr);
    vkDestroyShaderModule(context.device, fragmentShader, nullptr);
    vkDestroyShaderModule(context.device, shadowShader, nullptr);
    auto destroy = [](Buffer& b) {
        if (b.handle) vmaDestroyBuffer(context.allocator, b.handle, b.allocation);
    };
    vkDestroyDescriptorPool(context.device, scenePool, nullptr);
    vkDestroyDescriptorSetLayout(context.device, sceneLayout, nullptr);
    destroyShadowMap();
    destroyTexture();
    destroy(sceneBuffer);
    destroy(indices);
    destroy(vertices);
}

void update(double) {
    ImGui::SetNextWindowPos({12, 12}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({330, 0}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Shadow mapping", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Albedo: sphere.png");
        if (ImGui::Button("Reset all")) settings = Settings{};

        if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::DragFloat3("Position", glm::value_ptr(settings.cameraPosition), 0.05f, -20.f, 20.f);
            ImGui::SliderFloat("Yaw", &settings.cameraYaw, -180.f, 180.f, "%.0f deg");
            ImGui::SliderFloat("Pitch", &settings.cameraPitch, -89.f, 89.f, "%.0f deg");
            ImGui::SliderFloat("Roll", &settings.cameraRoll, -180.f, 180.f, "%.0f deg");
            ImGui::SliderFloat("Field of view", &settings.fieldOfView, 20.f, 100.f, "%.0f deg");
        }
        if (ImGui::CollapsingHeader("Directional light", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Azimuth", &settings.lightYaw, -180.f, 180.f, "%.0f deg");
            ImGui::SliderFloat("Elevation", &settings.lightElevation, -90.f, 90.f, "%.0f deg");
            ImGui::ColorEdit3("Light color", glm::value_ptr(settings.lightColor));
            ImGui::SliderFloat("Light intensity", &settings.lightIntensity, 0.f, 2.f);
        }
        if (ImGui::CollapsingHeader("Shadow map", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Ortho half-size", &settings.shadowExtent, 1.f, 8.f);
            ImGui::SliderFloat("Depth bias", &settings.depthBias, 0.f, 8.f);
            ImGui::SliderFloat("Slope bias", &settings.depthBiasSlope, 0.f, 4.f);
        }
        if (ImGui::CollapsingHeader("Ambient light")) {
            ImGui::ColorEdit3("Ambient color", glm::value_ptr(settings.ambientColor));
            ImGui::SliderFloat("Ambient intensity", &settings.ambientIntensity, 0.f, 1.f);
        }
        if (ImGui::CollapsingHeader("Material")) {
            ImGui::ColorEdit3("Specular color", glm::value_ptr(settings.specularColor));
            ImGui::SliderFloat("Shininess", &settings.shininess, 1.f, 128.f);
        }
    }
    ImGui::End();
}

void render(const graphics::internal::FrameData& fd) {
    auto cmd = fd.command_buffer;
    const auto extent = context.swapchain_extent;
    const float aspect = float(extent.width) / float(extent.height);
    auto projection = glm::perspective(glm::radians(settings.fieldOfView), aspect, 0.05f, 80.f);
    projection[1][1] *= -1;  // При положительной высоте viewport Vulkan направляет экранную Y вниз.

    // Поворот камеры переводит локальные направления «вперёд» и «вверх» в мировые.
    auto rotation = glm::rotate(glm::mat4(1), -glm::radians(settings.cameraYaw), {0, 1, 0});
    rotation = glm::rotate(rotation, glm::radians(settings.cameraPitch), {1, 0, 0});
    rotation = glm::rotate(rotation, glm::radians(settings.cameraRoll), {0, 0, 1});
    const glm::vec3 direction = rotation * glm::vec4(0, 0, -1, 0);
    const glm::vec3 up = rotation * glm::vec4(0, 1, 0, 0);
    const auto view = glm::lookAt(settings.cameraPosition, settings.cameraPosition + direction, up);

    const float azimuth = glm::radians(settings.lightYaw);
    const float elevation = glm::radians(settings.lightElevation);
    const glm::vec3 toLight{
        std::sin(azimuth) * std::cos(elevation),
        std::sin(elevation),
        std::cos(azimuth) * std::cos(elevation)
    };
    const glm::vec3 lightUp = std::abs(toLight.y) > 0.99f
        ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const auto lightView = glm::lookAt(toLight * 9.f, glm::vec3(0), lightUp);
    const float area = settings.shadowExtent;
    auto lightProjection = glm::ortho(-area, area, -area, area, 0.1f, 22.f);
    lightProjection[1][1] *= -1.f;
    const SceneData scene{
        projection * view,
        lightProjection * lightView,
        glm::vec4(settings.cameraPosition, 1.f),
        glm::vec4(toLight, 0.f),
        glm::vec4(settings.lightColor, settings.lightIntensity),
        glm::vec4(settings.ambientColor, settings.ambientIntensity),
        glm::vec4(settings.specularColor, settings.shininess)
    };
    // prepare() уже дождалась fence предыдущего кадра. GPU больше не читает старые данные.
    upload(sceneBuffer, &scene, sizeof(scene));

    check(vkResetCommandBuffer(cmd, 0), "reset command buffer");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &begin), "begin command buffer");
    renderShadowMap(cmd);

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
    drawScene(cmd);
    vkCmdEndRenderPass(cmd);
    check(vkEndCommandBuffer(cmd), "end command buffer");
}
} // namespace application
