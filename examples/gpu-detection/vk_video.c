/* vk_video.c: list the queue families of each Vulkan device and the video codecs of each queue.
 *   cc vk_video.c -o vk_video $(pkg-config --cflags --libs vulkan) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

static const struct { VkFlags bit; const char *name; } qn[] = {
    {VK_QUEUE_GRAPHICS_BIT, "graphics"}, {VK_QUEUE_COMPUTE_BIT, "compute"},
    {VK_QUEUE_TRANSFER_BIT, "transfer"}, {VK_QUEUE_VIDEO_DECODE_BIT_KHR, "VIDEO DECODE"},
    {VK_QUEUE_VIDEO_ENCODE_BIT_KHR, "VIDEO ENCODE"},
}, cn[] = {
    {VK_VIDEO_CODEC_OPERATION_DECODE_H264_BIT_KHR, "decode H.264"},
    {VK_VIDEO_CODEC_OPERATION_DECODE_H265_BIT_KHR, "decode HEVC"},
    {VK_VIDEO_CODEC_OPERATION_DECODE_AV1_BIT_KHR, "decode AV1"},
    {VK_VIDEO_CODEC_OPERATION_ENCODE_H264_BIT_KHR, "encode H.264"},
    {VK_VIDEO_CODEC_OPERATION_ENCODE_H265_BIT_KHR, "encode HEVC"},
};

int main(void)
{
    VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                             .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                               .pApplicationInfo = &app};
    VkInstance inst;
    if (vkCreateInstance(&ci, NULL, &inst) != VK_SUCCESS) { fprintf(stderr, "no driver\n"); return 1; }
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(inst, &n, NULL);
    VkPhysicalDevice *dev = calloc(n, sizeof *dev);
    vkEnumeratePhysicalDevices(inst, &n, dev);
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(dev[i], &p);
        uint32_t ne = 0, nq = 0;
        vkEnumerateDeviceExtensionProperties(dev[i], NULL, &ne, NULL);
        VkExtensionProperties *ext = calloc(ne, sizeof *ext);
        vkEnumerateDeviceExtensionProperties(dev[i], NULL, &ne, ext);
        printf("%s\n", p.deviceName);
        for (uint32_t k = 0; k < ne; k++)
            if (strstr(ext[k].extensionName, "_video_") || strstr(ext[k].extensionName, "dma_buf") ||
                strstr(ext[k].extensionName, "drm_format_modifier"))
                printf("  extension %s\n", ext[k].extensionName);
        /* BOOK:queues */
        vkGetPhysicalDeviceQueueFamilyProperties2(dev[i], &nq, NULL);
        VkQueueFamilyVideoPropertiesKHR *vp = calloc(nq, sizeof *vp);
        VkQueueFamilyProperties2 *q = calloc(nq, sizeof *q);
        for (uint32_t k = 0; k < nq; k++) {
            vp[k].sType = VK_STRUCTURE_TYPE_QUEUE_FAMILY_VIDEO_PROPERTIES_KHR;
            q[k].sType = VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2;
            q[k].pNext = &vp[k];
        }
        vkGetPhysicalDeviceQueueFamilyProperties2(dev[i], &nq, q);
        for (uint32_t k = 0; k < nq; k++) {
            printf("  queue family %u, %u queue(s):", k, q[k].queueFamilyProperties.queueCount);
            for (size_t b = 0; b < sizeof qn / sizeof *qn; b++)
                if (q[k].queueFamilyProperties.queueFlags & qn[b].bit)
                    printf(" %s", qn[b].name);
            for (size_t b = 0; b < sizeof cn / sizeof *cn; b++)
                if (vp[k].videoCodecOperations & cn[b].bit)
                    printf(", %s", cn[b].name);
            printf("\n");
        }
        /* BOOK:end */
        free(q); free(vp); free(ext);
    }
    free(dev);
    vkDestroyInstance(inst, NULL);
    return 0;
}
