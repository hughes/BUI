//! Real ash handles across the raw hosting ABI, without a second device or window system.
//! Run explicitly on Windows: cargo test -p blenderui-sys --no-default-features --features vulkan
//! --test vulkan_host -- --ignored --test-threads=1
//! SPDX-License-Identifier: GPL-2.0-or-later
#![cfg(all(windows, feature = "vulkan"))]

use std::ffi::{CStr, c_void};
use std::sync::atomic::{AtomicUsize, Ordering};

use blenderui_sys as sys;
use blenderui_sys::vulkan::{self, BuiVulkanContext, BuiVulkanImage, ash, vk};

static VALIDATION_MESSAGES: AtomicUsize = AtomicUsize::new(0);
const WIDTH: u32 = 32;
const HEIGHT: u32 = 24;

unsafe extern "system" fn validation_message(
    severity: vk::DebugUtilsMessageSeverityFlagsEXT,
    _types: vk::DebugUtilsMessageTypeFlagsEXT,
    data: *const vk::DebugUtilsMessengerCallbackDataEXT<'_>,
    _user: *mut c_void,
) -> vk::Bool32 {
    VALIDATION_MESSAGES.fetch_add(1, Ordering::Relaxed);
    let kind = if severity.contains(vk::DebugUtilsMessageSeverityFlagsEXT::ERROR) {
        "error"
    } else {
        "warning"
    };
    // SAFETY: Vulkan supplies a live callback structure and NUL-terminated message for this call.
    let message = unsafe { CStr::from_ptr((*data).p_message) }.to_string_lossy();
    eprintln!("bui gpu: Vulkan validation {kind}: {message}");
    vk::FALSE
}

struct Host {
    _entry: ash::Entry,
    instance: ash::Instance,
    device: ash::Device,
    debug: Option<(ash::ext::debug_utils::Instance, vk::DebugUtilsMessengerEXT)>,
    physical: vk::PhysicalDevice,
    family: u32,
    queue: vk::Queue,
    pool: vk::CommandPool,
    command: vk::CommandBuffer,
    fence: vk::Fence,
    buffer: vk::Buffer,
    memory: vk::DeviceMemory,
    raster: *mut sys::BuiRaster,
}

impl Host {
    fn new() -> Self {
        // SAFETY: this isolated test owns every handle created below. The matching Drop waits
        // for its queue, releases BUI first, then destroys only its own Vulkan resources.
        unsafe {
            let entry = ash::Entry::load().expect("Vulkan loader is required");
            let validation = std::env::var("BUI_GPU_DEBUG")
                .ok()
                .is_some_and(|value| value.parse::<u32>().unwrap_or(0) >= 2);
            let layers = [c"VK_LAYER_KHRONOS_validation".as_ptr()];
            let extensions = [ash::ext::debug_utils::NAME.as_ptr()];
            let app = vk::ApplicationInfo::default().api_version(vk::API_VERSION_1_1);
            let mut debug_info = vk::DebugUtilsMessengerCreateInfoEXT::default()
                .message_severity(
                    vk::DebugUtilsMessageSeverityFlagsEXT::WARNING | vk::DebugUtilsMessageSeverityFlagsEXT::ERROR,
                )
                .message_type(
                    vk::DebugUtilsMessageTypeFlagsEXT::GENERAL
                        | vk::DebugUtilsMessageTypeFlagsEXT::VALIDATION
                        | vk::DebugUtilsMessageTypeFlagsEXT::PERFORMANCE,
                )
                .pfn_user_callback(Some(validation_message));
            let mut info = vk::InstanceCreateInfo::default().application_info(&app);
            if validation {
                info = info
                    .enabled_layer_names(&layers)
                    .enabled_extension_names(&extensions)
                    .push_next(&mut debug_info);
            }
            let instance = entry
                .create_instance(&info, None)
                .expect("Vulkan 1.1 instance and requested validation layer");
            let debug = validation.then(|| {
                let loader = ash::ext::debug_utils::Instance::new(&entry, &instance);
                let messenger = loader
                    .create_debug_utils_messenger(&debug_info, None)
                    .expect("validation messenger");
                (loader, messenger)
            });
            let (physical, family) = instance
                .enumerate_physical_devices()
                .expect("physical devices")
                .into_iter()
                .find_map(|physical| {
                    let properties = instance.get_physical_device_properties(physical);
                    if properties.api_version < vk::API_VERSION_1_1 {
                        return None;
                    }
                    instance
                        .get_physical_device_queue_family_properties(physical)
                        .iter()
                        .position(|queue| queue.queue_count > 0 && queue.queue_flags.contains(vk::QueueFlags::GRAPHICS))
                        .map(|family| (physical, family as u32))
                })
                .expect("Vulkan 1.1 graphics device is required");
            let priorities = [1.0];
            let queues = [vk::DeviceQueueCreateInfo::default()
                .queue_family_index(family)
                .queue_priorities(&priorities)];
            let device = instance
                .create_device(
                    physical,
                    &vk::DeviceCreateInfo::default().queue_create_infos(&queues),
                    None,
                )
                .expect("host device");
            let queue = device.get_device_queue(family, 0);
            let mut host = Self {
                _entry: entry,
                instance,
                device,
                debug,
                physical,
                family,
                queue,
                pool: vk::CommandPool::null(),
                command: vk::CommandBuffer::null(),
                fence: vk::Fence::null(),
                buffer: vk::Buffer::null(),
                memory: vk::DeviceMemory::null(),
                raster: std::ptr::null_mut(),
            };
            host.pool = host
                .device
                .create_command_pool(
                    &vk::CommandPoolCreateInfo::default()
                        .queue_family_index(family)
                        .flags(vk::CommandPoolCreateFlags::RESET_COMMAND_BUFFER),
                    None,
                )
                .expect("command pool");
            host.command = host
                .device
                .allocate_command_buffers(
                    &vk::CommandBufferAllocateInfo::default()
                        .command_pool(host.pool)
                        .level(vk::CommandBufferLevel::PRIMARY)
                        .command_buffer_count(1),
                )
                .expect("primary command buffer")[0];
            host.fence = host
                .device
                .create_fence(&vk::FenceCreateInfo::default(), None)
                .expect("host fence");
            host.buffer = host
                .device
                .create_buffer(
                    &vk::BufferCreateInfo::default()
                        .size(u64::from(WIDTH * HEIGHT) * 4)
                        .usage(vk::BufferUsageFlags::TRANSFER_DST),
                    None,
                )
                .expect("readback buffer");
            let requirements = host.device.get_buffer_memory_requirements(host.buffer);
            let memory = host.instance.get_physical_device_memory_properties(host.physical);
            let memory_type_index = (0..memory.memory_type_count)
                .find(|&index| {
                    requirements.memory_type_bits & (1 << index) != 0
                        && memory.memory_types[index as usize]
                            .property_flags
                            .contains(vk::MemoryPropertyFlags::HOST_VISIBLE | vk::MemoryPropertyFlags::HOST_COHERENT)
                })
                .expect("coherent readback memory");
            host.memory = host
                .device
                .allocate_memory(
                    &vk::MemoryAllocateInfo::default()
                        .allocation_size(requirements.size)
                        .memory_type_index(memory_type_index),
                    None,
                )
                .expect("readback allocation");
            host.device
                .bind_buffer_memory(host.buffer, host.memory, 0)
                .expect("readback binding");
            host.raster = sys::BUI_raster_create(WIDTH as i32, HEIGHT as i32);
            assert!(!host.raster.is_null(), "BUI raster");
            host
        }
    }

    fn barrier(&self, image: vk::Image, before: vk::ImageLayout, after: vk::ImageLayout) {
        let barriers = [vk::ImageMemoryBarrier::default()
            .src_access_mask(vk::AccessFlags::MEMORY_READ | vk::AccessFlags::MEMORY_WRITE)
            .dst_access_mask(vk::AccessFlags::MEMORY_READ | vk::AccessFlags::MEMORY_WRITE)
            .old_layout(before)
            .new_layout(after)
            .src_queue_family_index(vk::QUEUE_FAMILY_IGNORED)
            .dst_queue_family_index(vk::QUEUE_FAMILY_IGNORED)
            .image(image)
            .subresource_range(
                vk::ImageSubresourceRange::default()
                    .aspect_mask(vk::ImageAspectFlags::COLOR)
                    .level_count(1)
                    .layer_count(1),
            )];
        // SAFETY: the test's primary buffer is recording; the BUI output is live and its known
        // layout is passed in. Every use executes once on this host's single graphics queue.
        unsafe {
            self.device.cmd_pipeline_barrier(
                self.command,
                vk::PipelineStageFlags::ALL_COMMANDS,
                vk::PipelineStageFlags::ALL_COMMANDS,
                vk::DependencyFlags::empty(),
                &[],
                &[],
                &barriers,
            )
        };
    }
}

impl Drop for Host {
    fn drop(&mut self) {
        // SAFETY: wait before freeing BUI's borrowed-device objects. A failed assertion may leave
        // an unsubmitted recording: reset it before destroying any referenced objects.
        unsafe {
            let _ = self.device.device_wait_idle();
            if self.pool != vk::CommandPool::null() {
                let _ = self
                    .device
                    .reset_command_pool(self.pool, vk::CommandPoolResetFlags::empty());
            }
            sys::BUI_raster_free(self.raster);
            self.device.destroy_buffer(self.buffer, None);
            self.device.free_memory(self.memory, None);
            self.device.destroy_fence(self.fence, None);
            self.device.destroy_command_pool(self.pool, None);
            self.device.destroy_device(None);
            if let Some((loader, messenger)) = &self.debug {
                loader.destroy_debug_utils_messenger(*messenger, None);
            }
            self.instance.destroy_instance(None);
        }
    }
}

#[test]
#[ignore = "requires a Windows Vulkan driver; explicit serialized hardware check"]
fn borrowed_ash_device_records_reads_back_and_survives_release() {
    VALIDATION_MESSAGES.store(0, Ordering::Relaxed);
    let host = Host::new();
    let context = BuiVulkanContext {
        instance: host.instance.handle(),
        physical_device: host.physical,
        device: host.device.handle(),
        queue_family: host.family,
        frame_count: 1,
    };
    // SAFETY: the host owns all handles and keeps them alive through the submitted fence. The
    // raster's GPU resources are released before the host's device is destroyed, including on panic.
    unsafe {
        assert_ne!(
            vulkan::BUI_raster_vulkan_attach(host.raster, &context),
            0,
            "borrowed attach"
        );
        host.device
            .begin_command_buffer(
                host.command,
                &vk::CommandBufferBeginInfo::default().flags(vk::CommandBufferUsageFlags::ONE_TIME_SUBMIT),
            )
            .expect("host begin");
        assert_ne!(
            vulkan::BUI_raster_vulkan_begin(host.raster, host.command, 0),
            0,
            "borrowed begin"
        );
        sys::BUI_raster_begin_frame(host.raster, WIDTH as i32, HEIGHT as i32);
        sys::BUI_raster_fill_rect(
            host.raster,
            0.0,
            0.0,
            WIDTH as f32,
            HEIGHT as f32,
            [0.25, 0.5, 0.75, 1.0].as_ptr(),
        );
        sys::BUI_raster_end_frame(host.raster);
        let mut output = BuiVulkanImage::default();
        assert_ne!(
            vulkan::BUI_raster_vulkan_end(host.raster, &mut output),
            0,
            "borrowed end"
        );
        assert_eq!((output.width, output.height), (WIDTH, HEIGHT));
        assert!(
            output.image != vk::Image::null()
                && output.view != vk::ImageView::null()
                && output.sampler != vk::Sampler::null()
        );
        assert!(output.layout == vk::ImageLayout::SHADER_READ_ONLY_OPTIMAL);
        assert_eq!(
            sys::BUI_raster_gpu_api(host.raster),
            sys::BUI_GPU_API_VULKAN,
            "no fallback"
        );
        assert!(
            sys::BUI_raster_pixels(host.raster).is_null(),
            "host owns readback and submission"
        );
        host.barrier(output.image, output.layout, vk::ImageLayout::TRANSFER_SRC_OPTIMAL);
        let copies = [vk::BufferImageCopy::default()
            .image_subresource(
                vk::ImageSubresourceLayers::default()
                    .aspect_mask(vk::ImageAspectFlags::COLOR)
                    .layer_count(1),
            )
            .image_extent(vk::Extent3D {
                width: WIDTH,
                height: HEIGHT,
                depth: 1,
            })];
        host.device.cmd_copy_image_to_buffer(
            host.command,
            output.image,
            vk::ImageLayout::TRANSFER_SRC_OPTIMAL,
            host.buffer,
            &copies,
        );
        host.barrier(output.image, vk::ImageLayout::TRANSFER_SRC_OPTIMAL, output.layout);
        let reads = [vk::MemoryBarrier::default()
            .src_access_mask(vk::AccessFlags::TRANSFER_WRITE)
            .dst_access_mask(vk::AccessFlags::HOST_READ)];
        host.device.cmd_pipeline_barrier(
            host.command,
            vk::PipelineStageFlags::TRANSFER,
            vk::PipelineStageFlags::HOST,
            vk::DependencyFlags::empty(),
            &reads,
            &[],
            &[],
        );
        host.device
            .end_command_buffer(host.command)
            .expect("host still owns command buffer");
        let commands = [host.command];
        let submits = [vk::SubmitInfo::default().command_buffers(&commands)];
        host.device
            .queue_submit(host.queue, &submits, host.fence)
            .expect("host submission");
        host.device
            .wait_for_fences(&[host.fence], true, u64::MAX)
            .expect("host fence");
        let pointer = host
            .device
            .map_memory(host.memory, 0, vk::WHOLE_SIZE, vk::MemoryMapFlags::empty())
            .expect("readback map");
        let pixels = std::slice::from_raw_parts(pointer.cast::<u32>(), (WIDTH * HEIGHT) as usize);
        let pixel = pixels[pixels.len() / 2];
        let actual = [(pixel >> 16) & 255, (pixel >> 8) & 255, pixel & 255];
        for (channel, expected) in actual.into_iter().zip([64_u32, 128, 191]) {
            assert!(
                channel.abs_diff(expected) <= 2,
                "actual borrowed Vulkan pixel {pixel:08x}"
            );
        }
        host.device.unmap_memory(host.memory);
        sys::BUI_raster_gpu_release(host.raster);
        let proof = host
            .device
            .create_buffer(
                &vk::BufferCreateInfo::default()
                    .size(16)
                    .usage(vk::BufferUsageFlags::TRANSFER_SRC),
                None,
            )
            .expect("borrowed host device survives BUI release");
        host.device.destroy_buffer(proof, None);
    }
    drop(host);
    assert_eq!(
        VALIDATION_MESSAGES.load(Ordering::Relaxed),
        0,
        "validation warning/error"
    );
}
