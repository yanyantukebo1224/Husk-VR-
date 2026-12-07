#include "HuskVROpenXRABI.hpp"

#include <cassert>
#include <cstddef>

using husk::vr::openxr::loaderInfoSupportsRuntimeInterfaceV1;

static XrNegotiateLoaderInfo validLoaderInfo() {
    XrNegotiateLoaderInfo info{};
    info.structType = XR_LOADER_INTERFACE_STRUCT_LOADER_INFO;
    info.structVersion = XR_LOADER_INFO_STRUCT_VERSION;
    info.structSize = sizeof(XrNegotiateLoaderInfo);
    info.minInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    info.maxInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    info.minApiVersion = XR_MAKE_VERSION(1, 0, 0);
    info.maxApiVersion = XR_MAKE_VERSION(1, 1, 65);
    return info;
}

int main() {
    assert(!loaderInfoSupportsRuntimeInterfaceV1(nullptr));

    auto info = validLoaderInfo();
    assert(loaderInfoSupportsRuntimeInterfaceV1(&info));

    info.maxInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION - 1;
    assert(!loaderInfoSupportsRuntimeInterfaceV1(&info));

    info = validLoaderInfo();
    info.minInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION + 1;
    assert(!loaderInfoSupportsRuntimeInterfaceV1(&info));

    info = validLoaderInfo();
    info.structType = XR_LOADER_INTERFACE_STRUCT_UNINTIALIZED;
    assert(!loaderInfoSupportsRuntimeInterfaceV1(&info));

    info = validLoaderInfo();
    info.structVersion++;
    assert(!loaderInfoSupportsRuntimeInterfaceV1(&info));

    info = validLoaderInfo();
    info.structSize = sizeof(XrNegotiateLoaderInfo) - 1;
    assert(!loaderInfoSupportsRuntimeInterfaceV1(&info));

    return 0;
}
