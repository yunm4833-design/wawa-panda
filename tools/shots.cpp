// 无界面渲染插件编辑器预览图：WawaPandaShots <输出.png> [缩放倍数]
#include "../Source/PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: WawaPandaShots <out.png> [scale]\n");
        return 1;
    }

    juce::ScopedJuceInitialiser_GUI gui;
    const auto scale = argc > 2 ? juce::String(argv[2]).getFloatValue() : 2.0f;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);

    WawaPandaAudioProcessor processor;
    processor.setPlayConfigDetails(2, 2, 48000.0, 512);
    processor.prepareToPlay(48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    editor->setResizable(false, false); // 不画右下角的缩放手柄
    editor->setVisible(true);

    // 让界面定时器和异步更新先跑一会儿，确保旋钮和熊猫都画出来。
    bool ok = false;
    juce::Image image;
    juce::Timer::callAfterDelay(800, [&]
    {
        image = editor->createComponentSnapshot(editor->getLocalBounds(), true, scale);
        out.deleteFile();
        juce::FileOutputStream stream(out);
        juce::PNGImageFormat png;
        ok = stream.openedOk() && png.writeImageToStream(image, stream);
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
    if (!ok)
        return 1;

    editor.reset();
    processor.releaseResources();
    std::printf("%s %dx%d\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    return 0;
}
