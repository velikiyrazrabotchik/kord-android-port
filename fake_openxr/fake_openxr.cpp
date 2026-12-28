#include <android/log.h>
#include <openxr/openxr.h>

#include <cstring>

#define LOG_TAG "FakeOpenXR"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

#define EXPORT __attribute__((visibility("default")))

namespace {

const XrInstance kFakeInstance = reinterpret_cast<XrInstance>(static_cast<uintptr_t>(0x12345678ULL));

template <typename T>
PFN_xrVoidFunction AsVoidPtr(T fn) {
    return reinterpret_cast<PFN_xrVoidFunction>(fn);
}

}  // namespace

extern "C" {

EXPORT XrResult XRAPI_CALL xrGetInstanceProcAddr(XrInstance instance, const char* name, PFN_xrVoidFunction* function) {
    LOGI("xrGetInstanceProcAddr(instance=%p, name=%s, function=%p)", reinterpret_cast<void*>(instance),
         name ? name : "(null)", reinterpret_cast<void*>(function));

    if (function == nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }

    *function = nullptr;
    if (name == nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }

    if (std::strcmp(name, "xrGetInstanceProcAddr") == 0) {
        *function = AsVoidPtr(&xrGetInstanceProcAddr);
    } else if (std::strcmp(name, "xrEnumerateInstanceExtensionProperties") == 0) {
        *function = AsVoidPtr(&xrEnumerateInstanceExtensionProperties);
    } else if (std::strcmp(name, "xrCreateInstance") == 0) {
        *function = AsVoidPtr(&xrCreateInstance);
    } else if (std::strcmp(name, "xrDestroyInstance") == 0) {
        *function = AsVoidPtr(&xrDestroyInstance);
    } else if (std::strcmp(name, "xrGetInstanceProperties") == 0) {
        *function = AsVoidPtr(&xrGetInstanceProperties);
    } else {
        LOGI("xrGetInstanceProcAddr: function '%s' is not implemented", name);
        return XR_ERROR_FUNCTION_UNSUPPORTED;
    }

    return XR_SUCCESS;
}

EXPORT XrResult XRAPI_CALL xrEnumerateInstanceExtensionProperties(const char* layerName, uint32_t propertyCapacityInput,
                                                                  uint32_t* propertyCountOutput,
                                                                  XrExtensionProperties* properties) {
    LOGI("xrEnumerateInstanceExtensionProperties(layerName=%s, propertyCapacityInput=%u, propertyCountOutput=%p, properties=%p)",
         layerName ? layerName : "(null)", propertyCapacityInput, reinterpret_cast<void*>(propertyCountOutput),
         reinterpret_cast<void*>(properties));

    if (propertyCountOutput == nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }

    *propertyCountOutput = 0;
    if (propertyCapacityInput > 0 && properties != nullptr) {
        std::memset(properties, 0, sizeof(XrExtensionProperties) * propertyCapacityInput);
    }
    return XR_SUCCESS;
}

EXPORT XrResult XRAPI_CALL xrCreateInstance(const XrInstanceCreateInfo* createInfo, XrInstance* instance) {
    LOGI("xrCreateInstance(createInfo=%p, instance=%p)", reinterpret_cast<const void*>(createInfo),
         reinterpret_cast<void*>(instance));

    if (createInfo != nullptr) {
        LOGI("  applicationName=%s engineName=%s apiVersion=%u.%u.%u enabledExtensionCount=%u",
             createInfo->applicationInfo.applicationName, createInfo->applicationInfo.engineName,
             XR_VERSION_MAJOR(createInfo->applicationInfo.apiVersion),
             XR_VERSION_MINOR(createInfo->applicationInfo.apiVersion),
             XR_VERSION_PATCH(createInfo->applicationInfo.apiVersion), createInfo->enabledExtensionCount);
    }

    if (instance == nullptr) {
        LOGE("xrCreateInstance: instance output pointer is null");
        return XR_ERROR_VALIDATION_FAILURE;
    }

    *instance = kFakeInstance;
    LOGI("xrCreateInstance: returning fake instance %p", reinterpret_cast<void*>(*instance));
    return XR_SUCCESS;
}

EXPORT XrResult XRAPI_CALL xrDestroyInstance(XrInstance instance) {
    LOGI("xrDestroyInstance(instance=%p)", reinterpret_cast<void*>(instance));
    return XR_SUCCESS;
}

EXPORT XrResult XRAPI_CALL xrGetInstanceProperties(XrInstance instance, XrInstanceProperties* instanceProperties) {
    LOGI("xrGetInstanceProperties(instance=%p, instanceProperties=%p)", reinterpret_cast<void*>(instance),
         reinterpret_cast<void*>(instanceProperties));

    if (instanceProperties == nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }

    std::memset(instanceProperties, 0, sizeof(*instanceProperties));
    instanceProperties->type = XR_TYPE_INSTANCE_PROPERTIES;
    std::strncpy(instanceProperties->runtimeName, "Oculus", XR_MAX_RUNTIME_NAME_SIZE - 1);
    instanceProperties->runtimeVersion = static_cast<XrVersion>(1ULL << 48);
    return XR_SUCCESS;
}

}  // extern "C"
