// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <QVariantMap>
#include <cstdint>
#include <stdexcept>
#include <utility>

namespace ptb::detail {

using Streams = QList<std::pair<uint, QVariantMap>>;

inline std::pair<uint, std::uint64_t> selectedStream(const Streams &streams, uint type)
{
    if (streams.size() != 1 || !streams.front().first || streams.front().first == UINT32_MAX)
        throw std::runtime_error("Sharing requires exactly one valid stream.");
    const auto &[node, info] = streams.front();
    const auto source = info.value("source_type");
    if ((source.typeId() != QMetaType::UInt && source.typeId() != QMetaType::Int) || source.toUInt() != type)
        throw std::runtime_error("The desktop did not confirm the requested source type. Sharing stopped.");
    const auto serial = info.value("pipewire-serial");
    if (info.contains("pipewire-serial") && (serial.typeId() != QMetaType::ULongLong || !serial.toULongLong()))
        throw std::runtime_error("The desktop returned an invalid PipeWire stream identifier.");
    return {node, serial.toULongLong()};
}

} // namespace ptb::detail
