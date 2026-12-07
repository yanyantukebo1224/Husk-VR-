/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_OPENXR_ABI_HPP
#define HUSK_VR_OPENXR_ABI_HPP

#include "OpenXR/openxr_loader_negotiation.h"

namespace husk::vr::openxr {

/*
 * This validates only the Khronos loader/runtime negotiation envelope.
 * It does not claim that a usable OpenXR runtime or any OpenXR commands
 * are implemented. The exported negotiation entry point will be added
 * together with the first real instance/dispatch implementation.
 */
bool loaderInfoSupportsRuntimeInterfaceV1(
    const XrNegotiateLoaderInfo* loaderInfo) noexcept;

} // namespace husk::vr::openxr

#endif /* HUSK_VR_OPENXR_ABI_HPP */
