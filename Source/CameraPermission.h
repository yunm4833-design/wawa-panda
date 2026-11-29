#pragma once

#include <functional>

enum class CameraAccess { granted, denied, missingHostPermission, unsupported };

// Called on the message thread. The completion also runs on that thread.
void requestWawaCameraAccess(std::function<void(CameraAccess)> completion);
