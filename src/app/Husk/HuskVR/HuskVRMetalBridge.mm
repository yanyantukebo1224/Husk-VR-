/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include "HuskVRMetalBridge.h"
#include <algorithm>
#include <mutex>
#import <dispatch/dispatch.h>

namespace {
std::mutex gMetalMutex;
__strong CAMetalLayer *gDisplayLayer = nil;
__strong id<MTLDevice> gDefaultDevice = nil;
__strong id<MTLRenderPipelineState> gPipeline = nil;
__strong id<MTLSamplerState> gSampler = nil;
__strong id<MTLDevice> gPipelineDevice = nil;
MTLPixelFormat gPipelineFormat = MTLPixelFormatInvalid;

bool preparePipeline(id<MTLDevice> device, MTLPixelFormat format) {
    if (gPipeline && gPipelineDevice == device && gPipelineFormat == format) return true;
    NSString *source = [NSString stringWithUTF8String:R"METAL(
#include <metal_stdlib>
using namespace metal;
struct VOut { float4 position [[position]]; float2 uv; };
struct Params { uint slice; float4 rect; };
vertex VOut vr_vertex(uint id [[vertex_id]]) {
    const float2 p[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
    const float2 uv[3] = { float2(0.0, 1.0), float2(2.0, 1.0), float2(0.0, -1.0) };
    VOut o; o.position = float4(p[id], 0.0, 1.0); o.uv = uv[id]; return o;
}
fragment float4 vr_fragment(VOut in [[stage_in]],
    texture2d_array<float> image [[texture(0)]],
    sampler smp [[sampler(0)]],
    constant Params &params [[buffer(0)]]) {
    float2 uv = mix(params.rect.xy, params.rect.zw, in.uv);
    return float4(image.sample(smp, uv, params.slice).rgb, 1.0);
}
)METAL"];
    NSError *error = nil;
    id<MTLLibrary> library = [device newLibraryWithSource:source options:nil error:&error];
    if (!library) return false;
    MTLRenderPipelineDescriptor *descriptor = [[MTLRenderPipelineDescriptor alloc] init];
    descriptor.vertexFunction = [library newFunctionWithName:@"vr_vertex"];
    descriptor.fragmentFunction = [library newFunctionWithName:@"vr_fragment"];
    descriptor.colorAttachments[0].pixelFormat = format;
    id<MTLRenderPipelineState> pipeline =
        [device newRenderPipelineStateWithDescriptor:descriptor error:&error];
    if (!pipeline) return false;
    MTLSamplerDescriptor *samplerDescriptor = [[MTLSamplerDescriptor alloc] init];
    samplerDescriptor.minFilter = MTLSamplerMinMagFilterLinear;
    samplerDescriptor.magFilter = MTLSamplerMinMagFilterLinear;
    samplerDescriptor.sAddressMode = MTLSamplerAddressModeClampToEdge;
    samplerDescriptor.tAddressMode = MTLSamplerAddressModeClampToEdge;
    id<MTLSamplerState> sampler = [device newSamplerStateWithDescriptor:samplerDescriptor];
    if (!sampler) return false;
    gPipeline = pipeline;
    gSampler = sampler;
    gPipelineDevice = device;
    gPipelineFormat = format;
    return true;
}
}

extern "C" int32_t husk_vr_metal_validate_command_queue(void *rawQueue) {
    if (!rawQueue) return 0;
    id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)rawQueue;
    id<MTLDevice> expected = nil;
    {
        std::lock_guard<std::mutex> lock(gMetalMutex);
        if (!gDefaultDevice) gDefaultDevice = MTLCreateSystemDefaultDevice();
        expected = gDefaultDevice;
    }
    return queue.device != nil && queue.device == expected ? 1 : 0;
}
extern "C" void *husk_vr_metal_retain_command_queue(void *rawQueue) {
    if (!husk_vr_metal_validate_command_queue(rawQueue)) return nullptr;
    id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)rawQueue;
    return (__bridge_retained void *)queue;
}
extern "C" int32_t husk_vr_metal_wait_queue_idle(void *rawQueue, int64_t timeoutNs) {
    if (!husk_vr_metal_validate_command_queue(rawQueue) || timeoutNs < 0) return -1;
    id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)rawQueue;
    id<MTLCommandBuffer> command = [queue commandBuffer];
    if (!command) return -1;
    dispatch_semaphore_t semaphore = dispatch_semaphore_create(0);
    [command addCompletedHandler:^(id<MTLCommandBuffer> completedCommand) {
        (void)completedCommand;
        dispatch_semaphore_signal(semaphore);
    }];
    [command commit];
    const dispatch_time_t deadline = timeoutNs == INT64_MAX
        ? DISPATCH_TIME_FOREVER : dispatch_time(DISPATCH_TIME_NOW, timeoutNs);
    if (dispatch_semaphore_wait(semaphore, deadline) != 0) return 0;
    return command.status == MTLCommandBufferStatusCompleted ? 1 : -1;
}

extern "C" void *husk_vr_metal_device_from_queue(void *rawQueue) {
    if (!husk_vr_metal_validate_command_queue(rawQueue)) return nullptr;
    id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)rawQueue;
    return (__bridge void *)queue.device;
}
extern "C" void *husk_vr_metal_default_device(void) {
    std::lock_guard<std::mutex> lock(gMetalMutex);
    if (!gDefaultDevice) gDefaultDevice = MTLCreateSystemDefaultDevice();
    return (__bridge void *)gDefaultDevice;
}
extern "C" void husk_vr_metal_release_object(void *object) {
    if (object) CFRelease((__bridge CFTypeRef)object);
}
extern "C" int32_t husk_vr_metal_enumerate_formats(
    void *rawQueue, uint32_t capacity, uint32_t *count, int64_t *formats) {
    if (!count || (capacity && !formats) ||
        !husk_vr_metal_validate_command_queue(rawQueue)) return 0;
    const int64_t supported[] = {
        static_cast<int64_t>(MTLPixelFormatBGRA8Unorm),
        static_cast<int64_t>(MTLPixelFormatRGBA8Unorm)
    };
    *count = 2;
    for (uint32_t i = 0; i < std::min(capacity, 2u); ++i) formats[i] = supported[i];
    return 1;
}
extern "C" void *husk_vr_metal_create_texture(
    void *rawDevice, uint32_t width, uint32_t height, uint32_t arraySize,
    uint32_t mipCount, int64_t pixelFormat, uint64_t usageFlags) {
    if (!rawDevice || !width || !height || !arraySize || mipCount != 1) return nullptr;
    id<MTLDevice> device = (__bridge id<MTLDevice>)rawDevice;
    if (!device) return nullptr;
    MTLTextureUsage usage = MTLTextureUsageShaderRead;
    if (usageFlags & 0x1) usage |= MTLTextureUsageRenderTarget;
    if (usageFlags & (0x4 | 0x10)) usage |= MTLTextureUsageShaderWrite;
    MTLTextureDescriptor *descriptor =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:(MTLPixelFormat)pixelFormat
            width:width height:height mipmapped:NO];
    descriptor.textureType = MTLTextureType2DArray;
    descriptor.arrayLength = arraySize;
    descriptor.mipmapLevelCount = mipCount;
    descriptor.sampleCount = 1;
    descriptor.storageMode = MTLStorageModePrivate;
    descriptor.usage = usage;
    id<MTLTexture> texture = [device newTextureWithDescriptor:descriptor];
    return texture ? (__bridge_retained void *)texture : nullptr;
}
extern "C" int32_t husk_vr_metal_is_display_attached(void) {
    std::lock_guard<std::mutex> lock(gMetalMutex);
    return gDisplayLayer != nil ? 1 : 0;
}
extern "C" void husk_vr_metal_attach_layer(void *rawLayer) {
    std::lock_guard<std::mutex> lock(gMetalMutex);
    gDisplayLayer = rawLayer ? (__bridge CAMetalLayer *)rawLayer : nil;
}
extern "C" void husk_vr_metal_detach_layer(void *rawLayer) {
    std::lock_guard<std::mutex> lock(gMetalMutex);
    if (!rawLayer || gDisplayLayer == (__bridge CAMetalLayer *)rawLayer) gDisplayLayer = nil;
}
extern "C" int32_t husk_vr_metal_present_stereo(
    void *rawQueue, void *rawLeft, uint32_t leftSlice,
    int32_t leftX, int32_t leftY, int32_t leftWidth, int32_t leftHeight,
    void *rawRight, uint32_t rightSlice,
    int32_t rightX, int32_t rightY, int32_t rightWidth, int32_t rightHeight) {
    if (!husk_vr_metal_validate_command_queue(rawQueue) || !rawLeft || !rawRight ||
        leftWidth <= 0 || leftHeight <= 0 || rightWidth <= 0 || rightHeight <= 0) return 0;
    id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)rawQueue;
    id<MTLTexture> left = (__bridge id<MTLTexture>)rawLeft;
    id<MTLTexture> right = (__bridge id<MTLTexture>)rawRight;
    CAMetalLayer *layer = nil;
    { std::lock_guard<std::mutex> lock(gMetalMutex); layer = gDisplayLayer; }
    if (!layer || left.device != queue.device || right.device != queue.device) return 0;
    layer.device = queue.device;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = YES;
    if (!preparePipeline(queue.device, layer.pixelFormat)) return 0;
    id<CAMetalDrawable> drawable = [layer nextDrawable];
    if (!drawable) return 0;
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = drawable.texture;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
    id<MTLCommandBuffer> command = [queue commandBuffer];
    id<MTLRenderCommandEncoder> encoder = command
        ? [command renderCommandEncoderWithDescriptor:pass] : nil;
    if (!encoder) return 0;
    const double halfWidth = static_cast<double>(drawable.texture.width) * 0.5;
    const double targetHeight = static_cast<double>(drawable.texture.height);
    struct Params { uint32_t slice; float rect[4]; };
    const auto drawEye = [&](id<MTLTexture> texture, uint32_t slice,
        int32_t x, int32_t y, int32_t width, int32_t heightPixels, double viewportX) {
        if (slice >= texture.arrayLength || x < 0 || y < 0 ||
            x + width > static_cast<int32_t>(texture.width) ||
            y + heightPixels > static_cast<int32_t>(texture.height)) return false;
        Params params{slice, {
            static_cast<float>(x) / static_cast<float>(texture.width),
            static_cast<float>(y) / static_cast<float>(texture.height),
            static_cast<float>(x + width) / static_cast<float>(texture.width),
            static_cast<float>(y + heightPixels) / static_cast<float>(texture.height)
        }};
        const MTLViewport viewport = {viewportX, 0, halfWidth, targetHeight, 0, 1};
        [encoder setViewport:viewport];
        [encoder setRenderPipelineState:gPipeline];
        [encoder setFragmentTexture:texture atIndex:0];
        [encoder setFragmentSamplerState:gSampler atIndex:0];
        [encoder setFragmentBytes:&params length:sizeof(params) atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        return true;
    };
    const bool ok = drawEye(left, leftSlice, leftX, leftY, leftWidth, leftHeight, 0) &&
        drawEye(right, rightSlice, rightX, rightY, rightWidth, rightHeight, halfWidth);
    [encoder endEncoding];
    if (!ok) return 0;
    [command presentDrawable:drawable];
    [command commit];
    return 1;
}
