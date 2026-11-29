#include "FaceLandmarker.h"

#include <BinaryData.h>
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>

#include <array>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace
{
constexpr int detectorSize = 128;
constexpr int landmarkSize = 192;
constexpr int previewSize = 144;
constexpr std::size_t anchorCount = 896;

struct Region
{
    juce::Point<float> centre;
    float side;
    float angle = 0.0f;

    juce::AffineTransform toSquare(int size) const
    {
        const auto length = static_cast<float>(size);
        return juce::AffineTransform::translation(-centre.x, -centre.y)
            .rotated(-angle).scaled(length / side).translated(length * 0.5f, length * 0.5f);
    }
};

juce::File runtimePath()
{
    const auto binaryDirectory = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
   #if JUCE_MAC
    return binaryDirectory.getParentDirectory().getChildFile("Frameworks/libonnxruntime.dylib");
   #elif JUCE_WINDOWS
    return binaryDirectory.getChildFile("onnxruntime.dll");
   #else
    return binaryDirectory.getChildFile("libonnxruntime.so");
   #endif
}

struct Runtime
{
    Runtime()
    {
        if (!library.open(runtimePath().getFullPathName()))
            throw std::runtime_error("ONNX Runtime is missing from this plug-in bundle");

        const auto getBase = reinterpret_cast<decltype(&OrtGetApiBase)>(library.getFunction("OrtGetApiBase"));
        const auto* api = getBase != nullptr ? getBase()->GetApi(ORT_API_VERSION) : nullptr;
        if (api == nullptr)
            throw std::runtime_error("Incompatible ONNX Runtime library");

        Ort::InitApi(api);
        environment = Ort::Env(ORT_LOGGING_LEVEL_FATAL, "WAWA PANDA");
        environment.DisableTelemetryEvents();
    }

    juce::DynamicLibrary library;
    Ort::Env environment { nullptr };
};

juce::Image imageToSquare(const juce::Image& frame, const Region& crop, int size, bool mirror = false)
{
    juce::Image square(juce::Image::RGB, size, size, true);
    juce::Graphics graphics(square);
    auto transform = crop.toSquare(size);
    if (mirror)
        transform = transform.followedBy(juce::AffineTransform::scale(-1.0f, 1.0f)
                                             .translated(static_cast<float>(size), 0.0f));
    graphics.drawImageTransformed(frame, transform);
    return square;
}

void fillInput(const juce::Image& frame, std::vector<float>& buffer, bool signedInput)
{
    const juce::Image::BitmapData pixels(frame, juce::Image::BitmapData::readOnly);
    const auto scale = signedInput ? 2.0f / 255.0f : 1.0f / 255.0f;
    const auto bias = signedInput ? 1.0f : 0.0f;
    auto* output = buffer.data();
    for (int y = 0; y < frame.getHeight(); ++y)
        for (int x = 0; x < frame.getWidth(); ++x)
        {
            const auto colour = pixels.getPixelColour(x, y);
            *output++ = static_cast<float>(colour.getRed()) * scale - bias;
            *output++ = static_cast<float>(colour.getGreen()) * scale - bias;
            *output++ = static_cast<float>(colour.getBlue()) * scale - bias;
        }
}

std::array<juce::Point<float>, anchorCount> createAnchors()
{
    // MediaPipe's fixed anchors: stride 8 has two per cell. Three stride-16
    // layers share a grid with six per cell.
    std::array<juce::Point<float>, anchorCount> anchors {};
    std::size_t index = 0;
    for (const auto grid : { 16, 8 })
        for (int y = 0; y < grid; ++y)
            for (int x = 0; x < grid; ++x)
                for (int repeat = 0; repeat < (grid == 16 ? 2 : 6); ++repeat)
                    anchors[index++] = { (static_cast<float>(x) + 0.5f) / static_cast<float>(grid),
                                         (static_cast<float>(y) + 0.5f) / static_cast<float>(grid) };
    return anchors;
}

float probability(float logit)
{
    return 1.0f / (1.0f + std::exp(-juce::jlimit(-100.0f, 100.0f, logit)));
}
}

class FaceLandmarker::Impl
{
public:
    Impl()
    {
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(1);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
        detector = Ort::Session(runtime->environment, WawaArt::FaceDetector_onnx,
                                WawaArt::FaceDetector_onnxSize, options);
        landmarks = Ort::Session(runtime->environment, WawaArt::FaceLandmarks_onnx,
                                 WawaArt::FaceLandmarks_onnxSize, options);
    }

    std::optional<MouthObservation> find(const juce::Image& frame)
    {
        if (!frame.isValid())
            return std::nullopt;
        const auto region = locateFace(frame);
        if (!region)
            return std::nullopt;

        fillInput(imageToSquare(frame, *region, landmarkSize), landmarkInput, false);
        const std::array<const char*, 2> outputs { "landmarks", "presence" };
        auto prediction = run(landmarks, landmarkInput, landmarkSize, outputs);
        const auto* coords = prediction[0].GetTensorData<float>();
        const auto presence = prediction[1].GetTensorData<float>()[0];
        if (!std::isfinite(presence) || probability(presence) < 0.62f)
            return std::nullopt;

        const auto fromTensor = region->toSquare(landmarkSize).inverted();
        const auto point = [&](int index)
        {
            auto x = coords[index * 3];
            auto y = coords[index * 3 + 1];
            fromTensor.transformPoint(x, y);
            return juce::Point<float> { x, y };
        };

        const auto left = point(61);
        const auto right = point(291);
        const auto innerUpper = point(13);
        const auto innerLower = point(14);
        const auto width = left.getDistanceFrom(right);
        const auto aperture = innerUpper.getDistanceFrom(innerLower);
        const auto eyeWidth = point(33).getDistanceFrom(point(263));
        if (!std::isfinite(width) || !std::isfinite(aperture) || !std::isfinite(eyeWidth)
            || width < 4.0f || eyeWidth < 8.0f || width > region->side)
        {
            return std::nullopt;
        }

        // 以同一张脸的尺寸归一化，因此前后移动不会直接改变张口度。
        const auto ratio = juce::jlimit(0.0f, 1.0f, aperture / width);
        const auto narrowness = juce::jlimit(0.0f, 1.0f, (0.63f - width / eyeWidth) / 0.25f);
        const auto rounded = narrowness * juce::jlimit(0.0f, 1.0f, ratio / 0.28f);
        const auto upper = point(0);
        const auto lower = point(17);
        const auto middle = (upper + lower) * 0.5f;
        if (!std::isfinite(middle.x) || !std::isfinite(middle.y))
            return std::nullopt;

        return MouthObservation { ratio, rounded,
            imageToSquare(frame, { middle, width * 1.95f, region->angle }, previewSize, true) };
    }

private:
    std::vector<Ort::Value> run(Ort::Session& session, std::vector<float>& input, int size,
                                const std::array<const char*, 2>& outputs)
    {
        const std::array<std::int64_t, 4> dimensions { 1, size, size, 3 };
        auto tensor = Ort::Value::CreateTensor<float>(memory, input.data(), input.size(),
                                                       dimensions.data(), dimensions.size());
        const char* inputNames[] { "t0" };
        return session.Run(Ort::RunOptions { nullptr }, inputNames, &tensor, 1,
                           outputs.data(), outputs.size());
    }

    std::optional<Region> locateFace(const juce::Image& frame)
    {
        const auto dimensions = frame.getBounds().toFloat();
        const Region full { dimensions.getCentre(), juce::jmax(dimensions.getWidth(), dimensions.getHeight()) };
        fillInput(imageToSquare(frame, full, detectorSize), detectorInput, true);
        const std::array<const char*, 2> outputs { "boxes", "scores" };
        auto prediction = run(detector, detectorInput, detectorSize, outputs);
        const auto* boxes = prediction[0].GetTensorData<float>();
        const auto* scores = prediction[1].GetTensorData<float>();
        const auto* peak = std::max_element(scores, scores + anchorCount);
        if (!std::isfinite(*peak) || probability(*peak) < 0.62f)
            return std::nullopt;

        const auto index = static_cast<std::size_t>(peak - scores);
        const auto* box = boxes + 16 * index;
        const auto anchor = anchors[index] * static_cast<float>(detectorSize);
        auto centre = anchor + juce::Point<float> { box[0], box[1] };
        centre = centre.transformedBy(full.toSquare(detectorSize).inverted());
        const auto side = juce::jmax(box[2], box[3]) / static_cast<float>(detectorSize) * full.side * 1.5f;
        const auto angle = std::atan2(box[7] - box[5], box[6] - box[4]);
        if (!std::isfinite(centre.x) || !std::isfinite(centre.y) || !std::isfinite(side)
            || !std::isfinite(angle) || side < 25.0f || side > full.side * 1.7f)
        {
            return std::nullopt;
        }
        return Region { centre, side, angle };
    }

    juce::SharedResourcePointer<Runtime> runtime;
    Ort::MemoryInfo memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Session detector { nullptr }, landmarks { nullptr };
    std::vector<float> detectorInput = std::vector<float>(detectorSize * detectorSize * 3);
    std::vector<float> landmarkInput = std::vector<float>(landmarkSize * landmarkSize * 3);
    const std::array<juce::Point<float>, anchorCount> anchors = createAnchors();
};

FaceLandmarker::FaceLandmarker() : impl(std::make_unique<Impl>()) {}
FaceLandmarker::~FaceLandmarker() = default;

std::optional<MouthObservation> FaceLandmarker::findMouth(const juce::Image& frame)
{
    return impl->find(frame);
}
