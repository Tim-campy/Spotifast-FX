// WASAPI process loopback includes only our owned Soloist PID and descendants.
// With FxSound's fxvad virtual endpoint installed, Soloist is routed there by
// a per-app preference (silent) and this worker plays the captured audio on
// the real output device. Without it, capture is observation only. Nothing
// here changes the default endpoint or a session or endpoint volume.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "audio.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <audioclientactivationparams.h>
#include <functiondiscoverykeys_devpkey.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
#include <wrl.h>
#include <wrl/implements.h>
#include <algorithm>
#include <atomic>
#include <string>
#include <vector>
using namespace Microsoft::WRL;
namespace {
void check(HRESULT result) { if (FAILED(result)) throw result; }
struct Handle {
    HANDLE value = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    ~Handle() { if (value) CloseHandle(value); }
    Handle(const Handle &) = delete;
    Handle() = default;
};
struct Activation : RuntimeClass<RuntimeClassFlags<ClassicCom>, IActivateAudioInterfaceCompletionHandler, FtmBase> {
    Handle done;
    HRESULT result = E_PENDING;
    ComPtr<IAudioClient> client;
    STDMETHODIMP ActivateCompleted(IActivateAudioInterfaceAsyncOperation *operation) override {
        ComPtr<IUnknown> object;
        HRESULT activated = E_FAIL;
        result = operation->GetActivateResult(&activated, &object);
        if (SUCCEEDED(result)) result = activated;
        if (SUCCEEDED(result)) result = object.As(&client);
        SetEvent(done.value);
        return S_OK;
    }
};
struct Capture {
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> packets;
    Handle ready;
    ~Capture() { if (client) client->Stop(); }
};

// Event codes beyond audio.h's 1-3, Windows only.
constexpr uint32_t RENDERING = 4;    // Soloist is on fxvad and we play it
constexpr uint32_t REROUTED = 5;     // route saved; a new Soloist will use it
constexpr uint32_t ROUTE_FAILED = 6; // route cleared; Soloist must restart
constexpr uint32_t CAPTURE_LOST = 7; // route kept; Soloist must restart
constexpr uint32_t DELAY = 0x10000;  // | milliseconds the render queue holds
// Reported once when the worker ends, for drift measurements (H6).
constexpr uint32_t DROPPED_MS = 0x20000; // | audio dropped to absorb drift
constexpr uint32_t REFILLS = 0x40000;    // | times the queue ran dry
constexpr uint32_t PLAYED_MIN = 0x80000; // | minutes the route played
constexpr uint32_t ROUTE_ALLOWED = 4; // control() bit
constexpr uint32_t KEEP_ROUTE = 8;    // control() bit: a capture loss may keep the route

constexpr UINT32 RATE = 48000;
// The render queue is kept between these, in frames: a refill after an
// underrun starts at TARGET, and frames past HIGH are dropped, which absorbs
// the drift between fxvad's clock and the real device's.
constexpr UINT32 TARGET = RATE * 40 / 1000;
constexpr UINT32 HIGH = RATE * 100 / 1000;

WAVEFORMATEX stereo_float() {
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 2;
    format.nSamplesPerSec = RATE;
    format.wBitsPerSample = 32;
    format.nBlockAlign = 8;
    format.nAvgBytesPerSec = RATE * 8;
    return format;
}

// FxSound names the adapter, not the endpoint, so a renamed or translated
// endpoint is still found. "DFX" is the driver's earlier name.
bool is_virtual(IMMDevice *device) {
    ComPtr<IPropertyStore> store;
    PROPVARIANT name;
    PropVariantInit(&name);
    bool found = SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store))
        && SUCCEEDED(store->GetValue(PKEY_DeviceInterface_FriendlyName, &name)) && name.vt == VT_LPWSTR
        && (wcscmp(name.pwszVal, L"FxSound Audio Enhancer") == 0 || wcscmp(name.pwszVal, L"DFX Audio Enhancer") == 0);
    PropVariantClear(&name);
    return found;
}

std::wstring id_of(IMMDevice *device) {
    LPWSTR id = nullptr;
    if (FAILED(device->GetId(&id))) return L"";
    std::wstring value = id;
    CoTaskMemFree(id);
    return value;
}

// The fxvad endpoint, and the device to play on: the default output, or the
// first other one when the default is fxvad itself, which would loop.
void find_devices(IMMDeviceEnumerator *devices, ComPtr<IMMDevice> &virtual_device, ComPtr<IMMDevice> &output) {
    ComPtr<IMMDeviceCollection> all;
    UINT count = 0;
    if (FAILED(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &all)) || FAILED(all->GetCount(&count))) return;
    ComPtr<IMMDevice> first_real;
    for (UINT i = 0; i < count; i++) {
        ComPtr<IMMDevice> device;
        if (FAILED(all->Item(i, &device))) continue;
        if (is_virtual(device.Get())) { if (!virtual_device) virtual_device = device; }
        else if (!first_real) first_real = device;
    }
    ComPtr<IMMDevice> fallback;
    if (SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &fallback)) && !is_virtual(fallback.Get()))
        output = fallback;
    else
        output = first_real;
}

// Whether `pid` has an active audio session on `device`.
bool plays_on(IMMDevice *device, DWORD pid) {
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> sessions;
    int count = 0;
    if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager))
        || FAILED(manager->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&count))) return false;
    for (int i = 0; i < count; i++) {
        ComPtr<IAudioSessionControl> session;
        ComPtr<IAudioSessionControl2> owned;
        DWORD owner = 0;
        AudioSessionState state = AudioSessionStateInactive;
        if (FAILED(sessions->GetSession(i, &session)) || FAILED(session.As(&owned))
            || FAILED(owned->GetProcessId(&owner)) || owner != pid) continue;
        if (SUCCEEDED(session->GetState(&state)) && state == AudioSessionStateActive) return true;
    }
    return false;
}

// Windows' per-app output preference, the one in Settings' volume mixer.
// Undocumented: this is the Windows 10 21H2+ layout EarTrumpet and SoundSwitch
// use, checked on build 26300 (docs/fx-route/experiments.md, H1(b)). Windows
// keeps it per executable path, and it only reaches streams opened later.
struct __declspec(uuid("ab3d4648-e242-459f-b02f-541c70306324")) IAudioPolicyConfigFactory : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE unused01() = 0; virtual HRESULT STDMETHODCALLTYPE unused02() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused03() = 0; virtual HRESULT STDMETHODCALLTYPE unused04() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused05() = 0; virtual HRESULT STDMETHODCALLTYPE unused06() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused07() = 0; virtual HRESULT STDMETHODCALLTYPE unused08() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused09() = 0; virtual HRESULT STDMETHODCALLTYPE unused10() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused11() = 0; virtual HRESULT STDMETHODCALLTYPE unused12() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused13() = 0; virtual HRESULT STDMETHODCALLTYPE unused14() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused15() = 0; virtual HRESULT STDMETHODCALLTYPE unused16() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused17() = 0; virtual HRESULT STDMETHODCALLTYPE unused18() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused19() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPersistedDefaultAudioEndpoint(UINT pid, EDataFlow, ERole, HSTRING device) = 0;
};

// Points `pid`'s future output at `endpoint`, or back at the default when
// `endpoint` is empty. Fails until the process has an audio session.
HRESULT persist_route(DWORD pid, const std::wstring &endpoint) {
    const wchar_t *name = L"Windows.Media.Internal.AudioPolicyConfig";
    HSTRING klass = nullptr, device = nullptr;
    ComPtr<IAudioPolicyConfigFactory> policy;
    HRESULT result = WindowsCreateString(name, static_cast<UINT32>(wcslen(name)), &klass);
    if (SUCCEEDED(result)) result = RoGetActivationFactory(klass, __uuidof(IAudioPolicyConfigFactory), &policy);
    std::wstring path = endpoint.empty() ? L"" : L"\\\\?\\SWD#MMDEVAPI#" + endpoint + L"#{e6327cad-dcec-4949-ae8a-991e976a79d2}";
    if (SUCCEEDED(result) && !path.empty()) result = WindowsCreateString(path.c_str(), static_cast<UINT32>(path.size()), &device);
    for (ERole role : {eConsole, eMultimedia})
        if (SUCCEEDED(result)) result = policy->SetPersistedDefaultAudioEndpoint(pid, eRender, role, device);
    if (device) WindowsDeleteString(device);
    if (klass) WindowsDeleteString(klass);
    return result;
}

struct Stats {
    UINT64 dropped = 0, refills = 0, since = 0;
};
// Flags a change of the default output or of a device's state, from
// Windows' notification thread; the worker looks at it between packets.
struct DeviceWatch : RuntimeClass<RuntimeClassFlags<ClassicCom>, IMMNotificationClient> {
    std::atomic<bool> changed{false};
    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eMultimedia) changed = true;
        return S_OK;
    }
    STDMETHODIMP OnDeviceStateChanged(LPCWSTR, DWORD) override { changed = true; return S_OK; }
    STDMETHODIMP OnDeviceRemoved(LPCWSTR) override { changed = true; return S_OK; }
    STDMETHODIMP OnDeviceAdded(LPCWSTR) override { return S_OK; }
    STDMETHODIMP OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};
struct Watching {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<DeviceWatch> watch = Make<DeviceWatch>();
    explicit Watching(IMMDeviceEnumerator *devices) : devices(devices) {
        if (watch && FAILED(devices->RegisterEndpointNotificationCallback(watch.Get()))) watch.Reset();
    }
    ~Watching() { if (watch) devices->UnregisterEndpointNotificationCallback(watch.Get()); }
    // A missed registration only means device changes are noticed when the
    // output breaks, so it asks for a look every time.
    bool changed() { return !watch || watch->changed.exchange(false); }
};

// Totals since the route started playing, at each pause and at the end.
void report(const Stats &stats, void *context, Event event) {
    auto clamp = [](UINT64 value) { return static_cast<uint32_t>(std::min<UINT64>(value, 0xFFFF)); };
    event(context, DROPPED_MS | clamp(stats.dropped * 1000 / RATE));
    event(context, REFILLS | clamp(stats.refills));
    event(context, PLAYED_MIN | clamp((GetTickCount64() - stats.since) / 60000));
}
struct Render {
    Stats &stats;
    explicit Render(Stats &stats) : stats(stats) {}
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> out;
    UINT32 size = 0;
    bool started = false;
    std::wstring device_id;
    ~Render() { if (client) client->Stop(); }
    void open(IMMDevice *device) {
        close();
        device_id = id_of(device);
        WAVEFORMATEX format = stereo_float();
        check(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client));
        check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
            2000000, 0, &format, nullptr));
        check(client->GetBufferSize(&size));
        check(client->GetService(IID_PPV_ARGS(&out)));
    }
    void close() {
        if (client) client->Stop();
        client.Reset();
        out.Reset();
        started = false;
        device_id.clear();
    }
    // Plays on the current output if it is not the one in use, or the old
    // one broke. Returns whether there is an output to play on.
    bool follow(IMMDeviceEnumerator *devices, bool broken) {
        ComPtr<IMMDevice> virtual_device, output;
        find_devices(devices, virtual_device, output);
        if (!output) { close(); return false; }
        if (!broken && client && id_of(output.Get()) == device_id) return true;
        try { open(output.Get()); return true; } catch (HRESULT) { close(); return false; }
    }
    void pause() {
        if (!started) return;
        check(client->Stop());
        check(client->Reset());
        started = false;
    }
    // Queues `frames` stereo frames; returns how many frames are now queued.
    UINT32 write(const float *samples, UINT32 frames) {
        UINT32 queued = 0;
        check(client->GetCurrentPadding(&queued));
        BYTE *data = nullptr;
        if (queued == 0) {
            if (started) stats.refills++;
            // Started or ran dry: give the device a cushion of silence.
            check(out->GetBuffer(TARGET, &data));
            check(out->ReleaseBuffer(TARGET, AUDCLNT_BUFFERFLAGS_SILENT));
            queued = TARGET;
        }
        if (queued > HIGH) {
            UINT32 drop = std::min(frames, queued - TARGET);
            samples += static_cast<size_t>(drop) * 2;
            frames -= drop;
            stats.dropped += drop;
        }
        frames = std::min(frames, size - queued);
        if (frames) {
            check(out->GetBuffer(frames, &data));
            std::copy_n(samples, static_cast<size_t>(frames) * 2, reinterpret_cast<float *>(data));
            check(out->ReleaseBuffer(frames, 0));
        }
        if (!started) { check(client->Start()); started = true; }
        return queued + frames;
    }
};
}
extern "C" int spotifast_soloist_audio(uint32_t pid, void *context, Control control, Process process, Event event) {
    HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(com)) return static_cast<int>(com);
    int result = 0;
    bool rendering = false;
    Stats stats;
    try {
        Capture capture;
        Render render(stats);
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> virtual_device, output;
        check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)));
        find_devices(devices.Get(), virtual_device, output);
        Watching watching(devices.Get());
        auto activation = Make<Activation>();
        if (!activation || !activation->done.value || !capture.ready.value) throw E_OUTOFMEMORY;
        AUDIOCLIENT_ACTIVATION_PARAMS parameters{};
        parameters.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        parameters.ProcessLoopbackParams.TargetProcessId = pid;
        parameters.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
        PROPVARIANT property{};
        property.vt = VT_BLOB;
        property.blob.cbSize = sizeof parameters;
        property.blob.pBlobData = reinterpret_cast<BYTE *>(&parameters);
        ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
        check(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient), &property, activation.Get(), &operation));
        const auto deadline = GetTickCount64() + 10000;
        while (WaitForSingleObject(activation->done.value, 50) != WAIT_OBJECT_0) {
            if ((control(context) & 1) || GetTickCount64() >= deadline) throw HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        }
        check(activation->result);
        capture.client = activation->client;
        WAVEFORMATEX format = stereo_float();
        check(capture.client->Initialize(AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,
            0, 0, &format, nullptr));
        check(capture.client->GetService(IID_PPV_ARGS(&capture.packets)));
        check(capture.client->SetEventHandle(capture.ready.value));
        bool playing = false, routed = false, decided = false;
        uint32_t reported_delay = 0;
        // Output health, and whether Soloist is still on fxvad: once a second.
        bool output_ok = true, heard = false;
        UINT64 next_look = 0, no_output_since = 0;
        int off_virtual = 0;
        // Gives up the route: Soloist goes back to its ordinary output.
        auto lose_route = [&] {
            render.close();
            rendering = false;
            persist_route(pid, L"");
            event(context, ROUTE_FAILED);
        };
        std::vector<float> samples;
        samples.reserve(4800);
        while (!(control(context) & 1)) {
            bool wanted = (control(context) & 2) != 0;
            if (wanted != playing) {
                if (wanted) check(capture.client->Start());
                else {
                    check(capture.client->Stop());
                    if (rendering) { render.pause(); report(stats, context, event); }
                    // Reset can succeed yet leave process loopback silent after
                    // Start on Windows. Drain pending packets without resetting
                    // the WASAPI client; event 2 still clears the Rust DSP/tap.
                    UINT32 pending = 0;
                    check(capture.packets->GetNextPacketSize(&pending));
                    while (pending) {
                        BYTE *data = nullptr;
                        UINT32 frames = 0;
                        DWORD flags = 0;
                        check(capture.packets->GetBuffer(&data, &frames, &flags, nullptr, nullptr));
                        check(capture.packets->ReleaseBuffer(frames));
                        check(capture.packets->GetNextPacketSize(&pending));
                    }
                    event(context, 2);
                }
                playing = wanted;
            }
            if (!playing) { Sleep(25); continue; }
            WaitForSingleObject(capture.ready.value, 50);
            UINT32 next = 0;
            check(capture.packets->GetNextPacketSize(&next));
            while (next && !(control(context) & 1)) {
                BYTE *data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                check(capture.packets->GetBuffer(&data, &frames, &flags, nullptr, nullptr));
                // Bound allocations even if a driver reports an invalid packet.
                if (frames > 24000) { capture.packets->ReleaseBuffer(frames); throw E_UNEXPECTED; }
                samples.resize(static_cast<size_t>(frames) * 2);
                if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) || !data) std::fill(samples.begin(), samples.end(), 0.f);
                else std::copy_n(reinterpret_cast<float *>(data), samples.size(), samples.begin());
                check(capture.packets->ReleaseBuffer(frames));
                if (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) event(context, 2);
                if (!routed && std::any_of(samples.begin(), samples.end(), [](float x) { return x != 0.f; })) {
                    routed = true; event(context, 1);
                }
                // Once Soloist plays, see where: on fxvad it needs our output;
                // elsewhere, save the route for the next Soloist and ask for one.
                if (routed && !decided) {
                    decided = true;
                    bool allowed = (control(context) & ROUTE_ALLOWED) != 0;
                    if (virtual_device && plays_on(virtual_device.Get(), pid)) {
                        bool opened = false;
                        if (allowed && output) {
                            try { render.open(output.Get()); opened = true; } catch (HRESULT) {}
                        }
                        if (opened) { rendering = true; stats.since = GetTickCount64(); event(context, RENDERING); }
                        else { persist_route(pid, L""); event(context, ROUTE_FAILED); }
                    } else if (virtual_device && allowed && output
                               && SUCCEEDED(persist_route(pid, id_of(virtual_device.Get())))) {
                        event(context, REROUTED);
                    }
                }
                if (control(context) & 2) process(context, samples.data(), samples.size(), RATE);
                if (rendering) {
                    heard |= std::any_of(samples.begin(), samples.end(), [](float x) { return x != 0.f; });
                    const auto now = GetTickCount64();
                    if (watching.changed() || (!output_ok && now >= next_look)) {
                        output_ok = render.follow(devices.Get(), !output_ok);
                        next_look = now + 500;
                    }
                    if (output_ok) {
                        try {
                            UINT32 queued = render.write(samples.data(), frames);
                            uint32_t delay = queued * 1000 / RATE;
                            if (delay > reported_delay + 5 || delay + 5 < reported_delay) {
                                reported_delay = delay;
                                event(context, DELAY | delay);
                            }
                            no_output_since = 0;
                        } catch (HRESULT) { output_ok = false; next_look = now; }
                    }
                    if (output_ok) no_output_since = 0;
                    else if (!no_output_since) no_output_since = now;
                    // Soloist playing elsewhere (fxvad gone, say) would be heard
                    // twice, and five seconds with no output at all is silence.
                    bool moved = false;
                    if (now >= next_look + 500 && heard) {
                        heard = false;
                        next_look = now;
                        off_virtual = plays_on(virtual_device.Get(), pid) ? 0 : off_virtual + 1;
                        moved = off_virtual >= 2;
                    }
                    if (moved || (no_output_since && now - no_output_since >= 5000)) lose_route();
                }
                check(capture.packets->GetNextPacketSize(&next));
            }
        }
    } catch (HRESULT error) { result = static_cast<int>(error); }
      catch (...) { result = static_cast<int>(E_FAIL); }
    // A capture that broke while the route played leaves Soloist silent on
    // fxvad: a new Soloist gets the route again once, then its ordinary output.
    if (rendering && result != 0 && !(control(context) & 1)) {
        if (control(context) & KEEP_ROUTE) event(context, CAPTURE_LOST);
        else { persist_route(pid, L""); event(context, ROUTE_FAILED); }
    }
    if (rendering) report(stats, context, event);
    CoUninitialize();
    return result;
}
