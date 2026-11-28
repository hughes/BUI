/* Offscreen presentation targets, equivalent to a host's swapchain compositor.
 * Device/bootstrap utilities live in vulkan_host_support.h, shared with the host tests.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "vulkan_host_support.h"

static const uint32_t present_vertex[] =
#include "vulkan_present.vert.inc"
    ;
static const uint32_t present_fragment[] =
#include "vulkan_present.frag.inc"
    ;

typedef struct Composite {
  VkDescriptorSetLayout descriptors;
  VkDescriptorPool pool;
  VkDescriptorSet sets[SLOTS];
  VkPipelineLayout layout;
  VkRenderPass passes[2];
  VkPipeline pipelines[2];
  VkImage images[SLOTS];
  VkDeviceMemory memory[SLOTS];
  VkImageView views[SLOTS];
  VkFramebuffer frames[SLOTS];
} Composite;

static int composite_create(Host *h, Composite *c)
{
  VkDescriptorSetLayoutBinding binding = {0};
  binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  binding.descriptorCount = 1;
  binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  VkDescriptorSetLayoutCreateInfo descriptors = {
      VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  descriptors.bindingCount = 1;
  descriptors.pBindings = &binding;
  VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SLOTS};
  VkDescriptorPoolCreateInfo pool = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool.maxSets = SLOTS;
  pool.poolSizeCount = 1;
  pool.pPoolSizes = &size;
  if (vkCreateDescriptorSetLayout(h->device, &descriptors, NULL, &c->descriptors) != VK_SUCCESS ||
      vkCreateDescriptorPool(h->device, &pool, NULL, &c->pool) != VK_SUCCESS) {
    return 0;
  }
  VkDescriptorSetLayout layouts[SLOTS];
  for (int i = 0; i < SLOTS; i++) {
    layouts[i] = c->descriptors;
  }
  VkDescriptorSetAllocateInfo allocate = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  allocate.descriptorPool = c->pool;
  allocate.descriptorSetCount = SLOTS;
  allocate.pSetLayouts = layouts;
  VkPushConstantRange constant = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(uint32_t)};
  VkPipelineLayoutCreateInfo layout = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout.setLayoutCount = 1;
  layout.pSetLayouts = &c->descriptors;
  layout.pushConstantRangeCount = 1;
  layout.pPushConstantRanges = &constant;
  if (vkAllocateDescriptorSets(h->device, &allocate, c->sets) != VK_SUCCESS ||
      vkCreatePipelineLayout(h->device, &layout, NULL, &c->layout) != VK_SUCCESS) {
    return 0;
  }
  for (int srgb = 0; srgb < 2; srgb++) {
    const VkFormat format = srgb ? VK_FORMAT_B8G8R8A8_SRGB : VK_FORMAT_B8G8R8A8_UNORM;
    VkAttachmentDescription attachment = {0};
    attachment.format = format;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference reference = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass = {0};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &reference;
    VkRenderPassCreateInfo pass = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    pass.attachmentCount = pass.subpassCount = 1;
    pass.pAttachments = &attachment;
    pass.pSubpasses = &subpass;
    if (vkCreateRenderPass(h->device, &pass, NULL, &c->passes[srgb]) != VK_SUCCESS) {
      return 0;
    }
    VkShaderModule modules[2] = {0};
    VkPipelineShaderStageCreateInfo stages[2] = {0};
    int ok = 1;
    for (int i = 0; i < 2; i++) {
      VkShaderModuleCreateInfo module = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
      module.pCode = i ? present_fragment : present_vertex;
      module.codeSize = i ? sizeof(present_fragment) : sizeof(present_vertex);
      ok = ok && vkCreateShaderModule(h->device, &module, NULL, &modules[i]) == VK_SUCCESS;
      stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
      stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
      stages[i].module = modules[i];
      stages[i].pName = "main";
    }
    VkPipelineVertexInputStateCreateInfo vertex = {
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo assembly = {
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport = {
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster = {
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples = {
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState blend = {0};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo colors = {
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    colors.attachmentCount = 1;
    colors.pAttachments = &blend;
    const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {
        VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;
    VkGraphicsPipelineCreateInfo pipeline = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pipeline.stageCount = 2;
    pipeline.pStages = stages;
    pipeline.pVertexInputState = &vertex;
    pipeline.pInputAssemblyState = &assembly;
    pipeline.pViewportState = &viewport;
    pipeline.pRasterizationState = &raster;
    pipeline.pMultisampleState = &samples;
    pipeline.pColorBlendState = &colors;
    pipeline.pDynamicState = &dynamic;
    pipeline.layout = c->layout;
    pipeline.renderPass = c->passes[srgb];
    if (ok) {
      ok = vkCreateGraphicsPipelines(h->device, VK_NULL_HANDLE, 1, &pipeline, NULL,
                                     &c->pipelines[srgb]) == VK_SUCCESS;
    }
    for (int i = 0; i < 2; i++) {
      vkDestroyShaderModule(h->device, modules[i], NULL);
    }
    if (!ok) {
      return 0;
    }
  }
  for (int i = 0; i < SLOTS; i++) {
    VkImageCreateInfo image = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = i & 1 ? VK_FORMAT_B8G8R8A8_SRGB : VK_FORMAT_B8G8R8A8_UNORM;
    image.extent = (VkExtent3D){SIDE, SIDE, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (vkCreateImage(h->device, &image, NULL, &c->images[i]) != VK_SUCCESS) {
      return 0;
    }
    VkMemoryRequirements need;
    vkGetImageMemoryRequirements(h->device, c->images[i], &need);
    VkMemoryAllocateInfo memory = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    memory.allocationSize = need.size;
    memory.memoryTypeIndex =
        memory_type(h, need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memory.memoryTypeIndex == UINT32_MAX ||
        vkAllocateMemory(h->device, &memory, NULL, &c->memory[i]) != VK_SUCCESS ||
        vkBindImageMemory(h->device, c->images[i], c->memory[i], 0) != VK_SUCCESS) {
      return 0;
    }
    VkImageViewCreateInfo view = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = c->images[i];
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = image.format;
    view.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(h->device, &view, NULL, &c->views[i]) != VK_SUCCESS) {
      return 0;
    }
    VkFramebufferCreateInfo frame = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    frame.renderPass = c->passes[i & 1];
    frame.attachmentCount = 1;
    frame.pAttachments = &c->views[i];
    frame.width = frame.height = SIDE;
    frame.layers = 1;
    if (vkCreateFramebuffer(h->device, &frame, NULL, &c->frames[i]) != VK_SUCCESS) {
      return 0;
    }
  }
  return 1;
}

static void composite_record(Host *h, Composite *c, int slot, const BuiVulkanImage *ui, int width,
                             int height)
{
  Slot *s = &h->slots[slot];
  const VkDescriptorImageInfo image = {ui->sampler, ui->view, ui->layout};
  VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  write.dstSet = c->sets[slot];
  write.descriptorCount = 1;
  write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  write.pImageInfo = &image;
  vkUpdateDescriptorSets(h->device, 1, &write, 0, NULL);
  VkRenderPassBeginInfo pass = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  pass.renderPass = c->passes[slot & 1];
  pass.framebuffer = c->frames[slot];
  pass.renderArea.extent = (VkExtent2D){(uint32_t)width, (uint32_t)height};
  vkCmdBeginRenderPass(s->command, &pass, VK_SUBPASS_CONTENTS_INLINE);
  const VkViewport viewport = {0, 0, (float)width, (float)height, 0, 1};
  vkCmdSetViewport(s->command, 0, 1, &viewport);
  vkCmdSetScissor(s->command, 0, 1, &pass.renderArea);
  vkCmdBindPipeline(s->command, VK_PIPELINE_BIND_POINT_GRAPHICS, c->pipelines[slot & 1]);
  vkCmdBindDescriptorSets(s->command, VK_PIPELINE_BIND_POINT_GRAPHICS, c->layout, 0, 1,
                          &c->sets[slot], 0, NULL);
  const uint32_t srgb = slot & 1;
  vkCmdPushConstants(s->command, c->layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(srgb), &srgb);
  vkCmdDraw(s->command, 3, 1, 0, 0);
  vkCmdEndRenderPass(s->command);
  barrier(s->command, c->images[slot], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  VkBufferImageCopy copy = {0};
  copy.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = (VkExtent3D){(uint32_t)width, (uint32_t)height, 1};
  vkCmdCopyImageToBuffer(s->command, c->images[slot], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         s->buffer, 1, &copy);
  VkMemoryBarrier read = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  read.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(s->command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1,
                       &read, 0, NULL, 0, NULL);
}

static void composite_free(Host *h, Composite *c)
{
  for (int i = 0; i < SLOTS; i++) {
    vkDestroyFramebuffer(h->device, c->frames[i], NULL);
    host_source_free(h, c->images[i], c->memory[i], c->views[i]);
  }
  for (int i = 0; i < 2; i++) {
    vkDestroyPipeline(h->device, c->pipelines[i], NULL);
    vkDestroyRenderPass(h->device, c->passes[i], NULL);
  }
  vkDestroyPipelineLayout(h->device, c->layout, NULL);
  vkDestroyDescriptorPool(h->device, c->pool, NULL);
  vkDestroyDescriptorSetLayout(h->device, c->descriptors, NULL);
}
