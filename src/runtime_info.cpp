#include <kimodo/kimodo.hpp>

#if defined(KIMODO_HAVE_GGML_VULKAN) || defined(KIMODO_HAVE_GGML_METAL)
#include <ggml-backend.h>
#endif
#if defined(KIMODO_HAVE_GGML_VULKAN)
#include <ggml-vulkan.h>
#endif
#if defined(KIMODO_HAVE_GGML_METAL)
#include <ggml-metal.h>
#endif

#ifndef KIMODO_VERSION_STRING
#define KIMODO_VERSION_STRING "unknown"
#endif
#ifndef KIMODO_COMMIT_STRING
#define KIMODO_COMMIT_STRING "unknown"
#endif

namespace kimodo {

build_information build() noexcept {
    build_information out;
    out.version = KIMODO_VERSION_STRING;
    out.commit = KIMODO_COMMIT_STRING;
#if defined(KIMODO_HAVE_GGML_VULKAN)
    out.vulkan = true;
#endif
#if defined(KIMODO_HAVE_GGML_METAL)
    out.metal = true;
#endif
    out.post_processing = model::post_processing_available();
    return out;
}

namespace {
#if defined(KIMODO_HAVE_GGML_VULKAN) || defined(KIMODO_HAVE_GGML_METAL)
// ggml's registry knows whether a device has its own memory.
gpu_type type_of(ggml_backend_dev_t device) {
    switch (ggml_backend_dev_type(device)) {
    case GGML_BACKEND_DEVICE_TYPE_GPU: return gpu_type::discrete;
    case GGML_BACKEND_DEVICE_TYPE_IGPU: return gpu_type::integrated;
    default: return gpu_type::unknown;
    }
}
#endif
} // namespace

std::vector<gpu_description> list_gpus() {
    std::vector<gpu_description> gpus;
#if defined(KIMODO_HAVE_GGML_VULKAN)
    // The registry's devices are the backend's, in the same order; the
    // registry is null when Vulkan cannot start at all.
    ggml_backend_reg_t registry = ggml_backend_vk_reg();
    const size_t known = registry ? ggml_backend_reg_dev_count(registry) : 0;
    const int count = ggml_backend_vk_get_device_count();
    for (int index = 0; index < count; ++index) {
        char name[256] = {};
        ggml_backend_vk_get_device_description(index, name, sizeof name);
        size_t free = 0, total = 0;
        ggml_backend_vk_get_device_memory(index, &free, &total);
        const gpu_type type = static_cast<size_t>(index) < known
            ? type_of(ggml_backend_reg_dev_get(registry, static_cast<size_t>(index)))
            : gpu_type::unknown;
        gpus.push_back({name, total, free, type});
    }
#endif
#if defined(KIMODO_HAVE_GGML_METAL)
    // Metal's one device, through ggml's backend registry.
    if (ggml_backend_reg_t registry = ggml_backend_metal_reg()) {
        for (size_t index = 0; index < ggml_backend_reg_dev_count(registry); ++index) {
            ggml_backend_dev_t device = ggml_backend_reg_dev_get(registry, index);
            size_t free = 0, total = 0;
            ggml_backend_dev_memory(device, &free, &total);
            const char *name = ggml_backend_dev_description(device);
            gpus.push_back({name ? name : "Metal", total, free, type_of(device)});
        }
    }
#endif
    return gpus;
}

unsigned default_gpu() {
    const auto gpus = list_gpus();
    for (size_t index = 0; index < gpus.size(); ++index)
        if (gpus[index].type == gpu_type::discrete) return static_cast<unsigned>(index);
    return 0;
}

} // namespace kimodo
