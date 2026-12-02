#pragma once

#include <Geode/Geode.hpp>
#include <asp/fs/Path.hpp>
#include <optional>

using PickImageResult = geode::Result<std::optional<asp::fs::Path>>;

/// Opens the system file picker for an image. The callback always runs on the
/// main thread, with the picked path, std::nullopt if the user cancelled, or an
/// error message.
///
/// On Windows this uses the native dialog directly instead of Geode's
/// file::pick, because MSVC crashes (C1001) compiling the async code that
/// file::pick needs. Other platforms use Geode's picker.
void pickImageFile(std::optional<asp::fs::Path> startDir, geode::Function<void(PickImageResult)> callback);
