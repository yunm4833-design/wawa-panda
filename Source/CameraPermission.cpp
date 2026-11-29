#include "CameraPermission.h"

#include <juce_core/juce_core.h>

void requestWawaCameraAccess(std::function<void(CameraAccess)> completion)
{
   #if JUCE_WINDOWS
    completion(CameraAccess::granted);
   #else
    completion(CameraAccess::unsupported);
   #endif
}
