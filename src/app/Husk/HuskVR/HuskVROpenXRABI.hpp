/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_OPENXR_ABI_HPP
#define HUSK_VR_OPENXR_ABI_HPP

#include "OpenXR/openxr_loader_negotiation.h"

namespace husk::vr::openxr {

bool loaderInfoSupportsRuntimeInterfaceV1(
    const XrNegotiateLoaderInfo* loaderInfo) noexcept;

} // namespace husk::vr::openxr

extern "C" {
XRAPI_ATTR XrResult XRAPI_CALL xrNegotiateLoaderRuntimeInterface(
    const XrNegotiateLoaderInfo* loaderInfo,
    XrNegotiateRuntimeRequest* runtimeRequest);
}

#endif /* HUSK_VR_OPENXR_ABI_HPP */
