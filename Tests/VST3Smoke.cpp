// Tests the shipped DLL through the actual VST3 host ABI, without linking plugin code.
#include <windows.h>
#include <pluginterfaces/base/ipluginbase.h>
#include <pluginterfaces/base/ibstream.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivstmessage.h>
#include <pluginterfaces/vst/ivsthostapplication.h>
#include <pluginterfaces/gui/iplugview.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace
{
int checks = 0;
void check(bool value, const char* message)
{
    ++checks;
    if (!value) throw std::runtime_error(message);
}

class Host final : public IHostApplication
{
public:
    tresult PLUGIN_API queryInterface(const TUID iid, void** object) override
    {
        *object = nullptr;
        if (std::memcmp(iid, IHostApplication::iid, 16) == 0 || std::memcmp(iid, FUnknown::iid, 16) == 0)
        {
            *object = static_cast<IHostApplication*>(this);
            addRef();
            return kResultOk;
        }
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return ++references; }
    uint32 PLUGIN_API release() override { return --references; }
    tresult PLUGIN_API getName(String128 name) override
    {
        const char* text = "Ember VST3 Smoke Host";
        std::fill(name, name + 128, char16(0));
        for (int i = 0; text[i]; ++i) name[i] = static_cast<char16>(text[i]);
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(TUID, TUID, void** object) override
    {
        *object = nullptr;
        return kNoInterface;
    }
private:
    uint32 references = 1;
};

class MemoryStream final : public IBStream
{
public:
    tresult PLUGIN_API queryInterface(const TUID iid, void** object) override
    {
        *object = nullptr;
        if (std::memcmp(iid, IBStream::iid, 16) == 0 || std::memcmp(iid, FUnknown::iid, 16) == 0)
        {
            *object = static_cast<IBStream*>(this);
            addRef();
            return kResultOk;
        }
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return ++references; }
    uint32 PLUGIN_API release() override { return --references; }
    tresult PLUGIN_API read(void* buffer, int32 count, int32* actual) override
    {
        if (count < 0) return kInvalidArgument;
        const auto amount = std::min(static_cast<size_t>(count), data.size() - position);
        std::memcpy(buffer, data.data() + position, amount);
        position += amount;
        if (actual) *actual = static_cast<int32>(amount);
        return kResultOk;
    }
    tresult PLUGIN_API write(void* buffer, int32 count, int32* actual) override
    {
        if (count < 0) return kInvalidArgument;
        data.resize(std::max(data.size(), position + static_cast<size_t>(count)));
        std::memcpy(data.data() + position, buffer, static_cast<size_t>(count));
        position += static_cast<size_t>(count);
        if (actual) *actual = count;
        return kResultOk;
    }
    tresult PLUGIN_API seek(int64 offset, int32 mode, int64* result) override
    {
        int64 next = offset;
        if (mode == kIBSeekCur) next += static_cast<int64>(position);
        else if (mode == kIBSeekEnd) next += static_cast<int64>(data.size());
        if (next < 0 || next > static_cast<int64>(data.size())) return kInvalidArgument;
        position = static_cast<size_t>(next);
        if (result) *result = next;
        return kResultOk;
    }
    tresult PLUGIN_API tell(int64* result) override
    {
        *result = static_cast<int64>(position);
        return kResultOk;
    }
    std::vector<char> data;
    size_t position = 0;
private:
    uint32 references = 1;
};

void exerciseProcessing(IComponent& component, IAudioProcessor& audio)
{
    check(audio.canProcessSampleSize(kSample32) == kResultOk, "32-bit audio unsupported");
    for (int channels : {1, 2})
        for (double rate : {44100.0, 48000.0, 96000.0})
        {
            SpeakerArrangement layout = channels == 1 ? SpeakerArr::kMono : SpeakerArr::kStereo;
            check(audio.setBusArrangements(&layout, 1, &layout, 1) == kResultOk, "Bus arrangement rejected");
            ProcessSetup setup{};
            setup.processMode = kRealtime;
            setup.symbolicSampleSize = kSample32;
            setup.maxSamplesPerBlock = 512;
            setup.sampleRate = rate;
            check(audio.setupProcessing(setup) == kResultOk, "setupProcessing failed");
            check(component.activateBus(kAudio, kInput, 0, true) == kResultOk, "Input bus activation failed");
            check(component.activateBus(kAudio, kOutput, 0, true) == kResultOk, "Output bus activation failed");
            check(component.setActive(true) == kResultOk, "Activation failed");
            check(audio.setProcessing(true) == kResultOk, "Start processing failed");
            check(audio.getLatencySamples() > 0 && audio.getLatencySamples() <= 256, "Invalid latency report");
            std::array<std::array<float, 512>, 2> input{}, output{};
            float* inputChannels[]{input[0].data(), input[1].data()};
            float* outputChannels[]{output[0].data(), output[1].data()};
            AudioBusBuffers inputBus{}, outputBus{};
            inputBus.numChannels = outputBus.numChannels = channels;
            inputBus.channelBuffers32 = inputChannels;
            outputBus.channelBuffers32 = outputChannels;
            ProcessData data{};
            data.processMode = kRealtime;
            data.symbolicSampleSize = kSample32;
            data.numInputs = data.numOutputs = 1;
            data.inputs = &inputBus;
            data.outputs = &outputBus;
            double energy = 0;
            int absolute = 0;
            for (int block = 0; block < 80; ++block)
            {
                data.numSamples = std::array<int, 4>{1, 63, 256, 512}[static_cast<size_t>(block % 4)];
                for (int i = 0; i < data.numSamples; ++i)
                    input[0][static_cast<size_t>(i)] = 0.2f * static_cast<float>(std::sin(6.283185307179586 * 997.0 * (absolute + i) / rate));
                outputBus.silenceFlags = 0;
                check(audio.process(data) == kResultOk, "Process call failed");
                for (int ch = 0; ch < channels; ++ch)
                    for (int i = 0; i < data.numSamples; ++i)
                    {
                        const auto sample = output[static_cast<size_t>(ch)][static_cast<size_t>(i)];
                        check(std::isfinite(sample), "Wrapper produced nonfinite audio");
                        if (ch == 0) energy += sample * sample;
                        else check(std::abs(sample) < 1e-6f, "Wrapper leaked between stereo channels");
                    }
                absolute += data.numSamples;
            }
            check(energy > 1.0, "Wrapper produced silence");
            check(audio.setProcessing(false) == kResultOk, "Stop processing failed");
            check(component.setActive(false) == kResultOk, "Deactivation failed");
            std::cout << "Processed " << channels << " channels at " << rate << " Hz; latency=" << audio.getLatencySamples() << '\n';
        }
}
}

int main(int argc, char** argv)
{
    try
    {
        check(argc == 2, "Usage: EmberVST3Smoke.exe <VST3 module binary path>");
        HMODULE module = LoadLibraryA(argv[1]);
        check(module != nullptr, "LoadLibrary failed for shipped VST3");
        const auto initialise = reinterpret_cast<bool (*)()>(GetProcAddress(module, "InitDll"));
        const auto shutdown = reinterpret_cast<bool (*)()>(GetProcAddress(module, "ExitDll"));
        const auto factoryFunction = reinterpret_cast<IPluginFactory* (PLUGIN_API*)()>(GetProcAddress(module, "GetPluginFactory"));
        check(initialise && shutdown && factoryFunction, "VST3 exports missing");
        check(initialise(), "InitDll failed");
        IPluginFactory* factory = factoryFunction();
        check(factory != nullptr, "Factory is null");
        PFactoryInfo factoryInfo{};
        check(factory->getFactoryInfo(&factoryInfo) == kResultOk, "Factory metadata failed");
        std::cout << "Vendor: " << factoryInfo.vendor << '\n';
        TUID componentID{};
        bool found = false;
        for (int i = 0; i < factory->countClasses(); ++i)
        {
            PClassInfo info{};
            check(factory->getClassInfo(i, &info) == kResultOk, "Class metadata failed");
            std::cout << "Class: " << info.name << " / " << info.category << '\n';
            if (std::strcmp(info.category, kVstAudioEffectClass) == 0)
            {
                std::memcpy(componentID, info.cid, 16);
                found = true;
            }
        }
        check(found, "No audio effect class exported");
        IComponent* component{};
        check(factory->createInstance(componentID, IComponent::iid, reinterpret_cast<void**>(&component)) == kResultOk && component,
              "Component creation failed");
        Host host;
        check(component->initialize(&host) == kResultOk, "Component initialization failed");
        IAudioProcessor* audio{};
        check(component->queryInterface(IAudioProcessor::iid, reinterpret_cast<void**>(&audio)) == kResultOk && audio,
              "Audio processor interface missing");
        TUID controllerID{};
        check(component->getControllerClassId(controllerID) == kResultOk, "Controller class missing");
        IEditController* controller{};
        check(factory->createInstance(controllerID, IEditController::iid, reinterpret_cast<void**>(&controller)) == kResultOk && controller,
              "Controller creation failed");
        check(controller->initialize(&host) == kResultOk, "Controller initialization failed");
        IConnectionPoint *componentConnection{}, *controllerConnection{};
        check(component->queryInterface(IConnectionPoint::iid, reinterpret_cast<void**>(&componentConnection)) == kResultOk, "Component connection missing");
        check(controller->queryInterface(IConnectionPoint::iid, reinterpret_cast<void**>(&controllerConnection)) == kResultOk, "Controller connection missing");
        check(componentConnection->connect(controllerConnection) == kResultOk, "Component connection failed");
        check(controllerConnection->connect(componentConnection) == kResultOk, "Controller connection failed");
        check(controller->getParameterCount() >= 21, "Expected 21 host parameters");
        ParamID driveID{};
        bool foundDrive = false;
        constexpr char16 driveTitle[]{'D', 'r', 'i', 'v', 'e', 0};
        for (int i = 0; i < controller->getParameterCount(); ++i)
        {
            ParameterInfo info{};
            check(controller->getParameterInfo(i, info) == kResultOk, "Parameter metadata failed");
            check(std::isfinite(controller->getParamNormalized(info.id)), "Invalid host parameter value");
            if (std::equal(std::begin(driveTitle), std::end(driveTitle), info.title))
            {
                driveID = info.id;
                foundDrive = true;
            }
        }
        check(foundDrive, "Drive parameter missing");
        const auto savedDrive = controller->getParamNormalized(driveID);
        MemoryStream state;
        check(component->getState(&state) == kResultOk && !state.data.empty(), "Component state saving failed");
        const auto changedDrive = savedDrive < 0.5 ? 0.75 : 0.25;
        check(controller->setParamNormalized(driveID, changedDrive) == kResultOk
              && std::abs(controller->getParamNormalized(driveID) - changedDrive) < 1e-6,
              "Could not change controller Drive before restoring state");
        state.position = 0;
        check(component->setState(&state) == kResultOk, "Component state restoring failed");
        state.position = 0;
        const auto controllerStateResult = controller->setComponentState(&state);
        // JUCE synchronizes parameters before returning the SDK base method's kNotImplemented.
        check(controllerStateResult == kResultOk || controllerStateResult == kNotImplemented,
              "Controller state restoring failed");
        check(std::abs(controller->getParamNormalized(driveID) - savedDrive) < 1e-6,
              "Controller Drive did not synchronize with restored component state");
        exerciseProcessing(*component, *audio);
        auto* view = controller->createView(ViewType::kEditor);
        check(view != nullptr, "Editor view factory failed");
        ViewRect rect{};
        check(view->getSize(&rect) == kResultOk && rect.getWidth() >= 600 && rect.getHeight() >= 400, "Editor size invalid");
        view->release();
        componentConnection->disconnect(controllerConnection);
        controllerConnection->disconnect(componentConnection);
        componentConnection->release();
        controllerConnection->release();
        controller->terminate();
        controller->release();
        audio->release();
        component->terminate();
        component->release();
        factory->release();
        check(shutdown(), "ExitDll failed");
        FreeLibrary(module);
        std::cout << "PASS: " << checks << " VST3 ABI checks (DLL loading, factory, parameters, state, editor, mono/stereo audio).\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << " (Win32=" << GetLastError() << ")\n";
        return 1;
    }
}
