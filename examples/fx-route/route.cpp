// FX route experiment for H1(b) and H2.
//   route <target endpoint id> <child open delay ms> <route after ms>
// Spawns itself as a child that plays a quiet 440 Hz tone on the default
// render endpoint (MMDeviceEnumerator + IAudioClient3, like Soloist), routes
// only that child to the target endpoint with IAudioPolicyConfig, then
// measures: process loopback of the child (H2), endpoint loopback of the
// target, and on which endpoint the child's audio session lives. The route
// is cleared again before exit. The default endpoint is never changed.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmreg.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <audioclientactivationparams.h>
#include <functiondiscoverykeys_devpkey.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <atomic>
using namespace Microsoft::WRL;

#define CHECK(x) do { HRESULT h_ = (x); if (FAILED(h_)) { wprintf(L"FAILED 0x%08lx: %S\n", (unsigned long)h_, #x); return -1; } } while (0)

// Windows 10 21H2+ layout, as used by EarTrumpet and SoundSwitch.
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
    virtual HRESULT STDMETHODCALLTYPE GetPersistedDefaultAudioEndpoint(UINT pid, EDataFlow, ERole, HSTRING *device) = 0;
};
static const wchar_t *RENDER_INTERFACE = L"{e6327cad-dcec-4949-ae8a-991e976a79d2}";

static int child(int delay) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (delay > 0) {
        // A silent primer stream gives the process an audio session first.
        ComPtr<IMMDeviceEnumerator> pe; ComPtr<IMMDevice> pd; ComPtr<IAudioClient> pc; WAVEFORMATEX *pf = nullptr;
        CHECK(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&pe)));
        CHECK(pe->GetDefaultAudioEndpoint(eRender, eConsole, &pd));
        CHECK(pd->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &pc));
        CHECK(pc->GetMixFormat(&pf));
        CHECK(pc->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 2000000, 0, pf, nullptr));
    }
    Sleep(delay);
    ComPtr<IMMDeviceEnumerator> e;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient3> client;
    ComPtr<IAudioRenderClient> render;
    WAVEFORMATEX *format = nullptr;
    LPWSTR id = nullptr;
    CHECK(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e)));
    CHECK(e->GetDefaultAudioEndpoint(eRender, eConsole, &device));
    device->GetId(&id);
    wprintf(L"child: GetDefaultAudioEndpoint -> %s\n", id);
    fflush(stdout);
    CHECK(device->Activate(__uuidof(IAudioClient3), CLSCTX_ALL, nullptr, &client));
    CHECK(client->GetMixFormat(&format));
    CHECK(client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 2000000, 0, format, nullptr));
    CHECK(client->GetService(IID_PPV_ARGS(&render)));
    UINT32 size = 0;
    client->GetBufferSize(&size);
    CHECK(client->Start());
    double phase = 0, step = 2 * 3.14159265358979 * 440 / format->nSamplesPerSec;
    for (auto end = GetTickCount64() + 8000; GetTickCount64() < end; Sleep(10)) {
        UINT32 padding = 0;
        client->GetCurrentPadding(&padding);
        UINT32 frames = size - padding;
        BYTE *data = nullptr;
        if (!frames || FAILED(render->GetBuffer(frames, &data))) continue;
        float *out = reinterpret_cast<float *>(data);
        for (UINT32 i = 0; i < frames; i++, phase += step)
            for (int c = 0; c < format->nChannels; c++) *out++ = 0.05f * (float)sin(phase);
        render->ReleaseBuffer(frames, 0);
    }
    client->Stop();
    return 0;
}

struct Activation : RuntimeClass<RuntimeClassFlags<ClassicCom>, IActivateAudioInterfaceCompletionHandler, FtmBase> {
    HANDLE done = CreateEvent(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = E_PENDING;
    ComPtr<IAudioClient> client;
    STDMETHODIMP ActivateCompleted(IActivateAudioInterfaceAsyncOperation *op) override {
        ComPtr<IUnknown> object;
        HRESULT activated = E_FAIL;
        result = op->GetActivateResult(&activated, &object);
        if (SUCCEEDED(result)) result = activated;
        if (SUCCEEDED(result)) result = object.As(&client);
        SetEvent(done);
        return S_OK;
    }
};

// Reads float32 packets for `ms` and returns the RMS.
static double measure(IAudioClient *client, int ms) {
    ComPtr<IAudioCaptureClient> packets;
    if (FAILED(client->GetService(IID_PPV_ARGS(&packets))) || FAILED(client->Start())) return -1;
    double sum = 0;
    size_t count = 0;
    for (auto end = GetTickCount64() + ms; GetTickCount64() < end; Sleep(10)) {
        UINT32 next = 0;
        while (SUCCEEDED(packets->GetNextPacketSize(&next)) && next) {
            BYTE *data; UINT32 frames; DWORD flags;
            if (FAILED(packets->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) break;
            WAVEFORMATEX *f = nullptr;
            size_t n = (size_t)frames * 2;
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT))
                for (size_t i = 0; i < n; i++) { float v = reinterpret_cast<float *>(data)[i]; sum += v * v; }
            count += n;
            packets->ReleaseBuffer(frames);
            (void)f;
        }
    }
    client->Stop();
    return count ? sqrt(sum / count) : 0;
}

static double process_loopback(DWORD pid, int ms) {
    auto activation = Make<Activation>();
    AUDIOCLIENT_ACTIVATION_PARAMS p{};
    p.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    p.ProcessLoopbackParams.TargetProcessId = pid;
    p.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
    PROPVARIANT v{};
    v.vt = VT_BLOB; v.blob.cbSize = sizeof p; v.blob.pBlobData = reinterpret_cast<BYTE *>(&p);
    ComPtr<IActivateAudioInterfaceAsyncOperation> op;
    if (FAILED(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient), &v, activation.Get(), &op))) return -1;
    WaitForSingleObject(activation->done, 5000);
    if (FAILED(activation->result)) return -1;
    WAVEFORMATEX f{WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 384000, 8, 32, 0};
    if (FAILED(activation->client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM, 2000000, 0, &f, nullptr))) return -1;
    return measure(activation->client.Get(), ms);
}

static double endpoint_loopback(IMMDevice *device, int ms) {
    ComPtr<IAudioClient> client;
    WAVEFORMATEX f{WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 384000, 8, 32, 0};
    if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client))) return -1;
    if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 2000000, 0, &f, nullptr))) return -1;
    return measure(client.Get(), ms);
}

// Prints every active render endpoint that holds a session of `pid`.
static void sessions(IMMDeviceEnumerator *e, DWORD pid) {
    ComPtr<IMMDeviceCollection> all;
    e->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &all);
    UINT n = 0;
    all->GetCount(&n);
    for (UINT i = 0; i < n; i++) {
        ComPtr<IMMDevice> d; ComPtr<IAudioSessionManager2> m; ComPtr<IAudioSessionEnumerator> list;
        ComPtr<IPropertyStore> props; PROPVARIANT name; PropVariantInit(&name);
        all->Item(i, &d);
        d->OpenPropertyStore(STGM_READ, &props);
        props->GetValue(PKEY_Device_FriendlyName, &name);
        if (FAILED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &m)) || FAILED(m->GetSessionEnumerator(&list))) continue;
        int count = 0;
        list->GetCount(&count);
        for (int s = 0; s < count; s++) {
            ComPtr<IAudioSessionControl> c; ComPtr<IAudioSessionControl2> c2; DWORD owner = 0; AudioSessionState state;
            list->GetSession(s, &c);
            if (FAILED(c.As(&c2)) || FAILED(c2->GetProcessId(&owner)) || owner != pid) continue;
            c->GetState(&state);
            wprintf(L"  session of child on: %s (state %s)\n", name.pwszVal,
                    state == AudioSessionStateActive ? L"ACTIVE" : state == AudioSessionStateInactive ? L"inactive" : L"expired");
        }
        PropVariantClear(&name);
    }
}

static HRESULT route(IAudioPolicyConfigFactory *policy, DWORD pid, const std::wstring &device) {
    HSTRING value = nullptr;
    if (!device.empty()) WindowsCreateString(device.c_str(), (UINT32)device.size(), &value);
    HRESULT hr = S_OK;
    for (ERole role : {eConsole, eMultimedia})
        if (SUCCEEDED(hr)) hr = policy->SetPersistedDefaultAudioEndpoint(pid, eRender, role, value);
    if (value) WindowsDeleteString(value);
    return hr;
}

int wmain(int argc, wchar_t **argv) {
    if (argc == 3 && std::wstring(argv[1]) == L"child") return child(_wtoi(argv[2]));
    // route set <pid> <endpoint id> | route clear <pid> | route watch <pid> <endpoint id>
    if (argc >= 3 && (std::wstring(argv[1]) == L"set" || std::wstring(argv[1]) == L"clear" || std::wstring(argv[1]) == L"watch")) {
        std::wstring mode = argv[1];
        DWORD pid = wcstoul(argv[2], nullptr, 10);
        CHECK(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        RoInitialize(RO_INIT_MULTITHREADED);
        ComPtr<IMMDeviceEnumerator> e;
        CHECK(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e)));
        if (mode == L"watch") {
            ComPtr<IMMDevice> t;
            CHECK(e->GetDevice(argv[3], &t));
            sessions(e.Get(), pid);
            double trms = 0, prms = 0;
            std::thread other([&] { trms = endpoint_loopback(t.Get(), 2000); });
            prms = process_loopback(pid, 2000);
            other.join();
            wprintf(L"RMS process loopback: %.4f; RMS target endpoint loopback: %.4f\n", prms, trms);
            return 0;
        }
        HSTRING klass = nullptr;
        const wchar_t *cls = L"Windows.Media.Internal.AudioPolicyConfig";
        WindowsCreateString(cls, (UINT32)wcslen(cls), &klass);
        ComPtr<IAudioPolicyConfigFactory> policy;
        CHECK(RoGetActivationFactory(klass, __uuidof(IAudioPolicyConfigFactory), &policy));
        std::wstring device = mode == L"set" ? L"\\\\?\\SWD#MMDEVAPI#" + std::wstring(argv[3]) + L"#" + RENDER_INTERFACE : L"";
        wprintf(L"%s hr=0x%08lx\n", mode.c_str(), (unsigned long)route(policy.Get(), pid, device));
        return 0;
    }
    if (argc != 4) { wprintf(L"usage: route <endpoint id> <child open delay ms> <route after ms>\n"); return 2; }
    std::wstring target = argv[1];
    int open_delay = _wtoi(argv[2]), route_after = _wtoi(argv[3]);
    CHECK(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    CHECK(RoInitialize(RO_INIT_MULTITHREADED) == S_FALSE ? S_OK : S_OK);
    ComPtr<IMMDeviceEnumerator> e;
    ComPtr<IMMDevice> target_device;
    CHECK(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e)));
    CHECK(e->GetDevice(target.c_str(), &target_device));
    HSTRING klass = nullptr;
    const wchar_t *name = L"Windows.Media.Internal.AudioPolicyConfig";
    WindowsCreateString(name, (UINT32)wcslen(name), &klass);
    ComPtr<IAudioPolicyConfigFactory> policy;
    CHECK(RoGetActivationFactory(klass, __uuidof(IAudioPolicyConfigFactory), &policy));

    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring command = L"\"" + std::wstring(self) + L"\" child " + std::to_wstring(open_delay);
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 1;
    wprintf(L"child pid %lu, opens its stream after %d ms; routing after %d ms\n", pi.dwProcessId, open_delay, route_after);
    Sleep(route_after);
    std::wstring device = L"\\\\?\\SWD#MMDEVAPI#" + target + L"#" + RENDER_INTERFACE;
    HRESULT set = route(policy.Get(), pi.dwProcessId, device);
    HSTRING read = nullptr;
    policy->GetPersistedDefaultAudioEndpoint(pi.dwProcessId, eRender, eMultimedia, &read);
    wprintf(L"SetPersistedDefaultAudioEndpoint hr=0x%08lx; Get -> %s\n", (unsigned long)set, read ? WindowsGetStringRawBuffer(read, nullptr) : L"(null)");

    Sleep(max(0, open_delay - route_after) + 1500);
    sessions(e.Get(), pi.dwProcessId);
    double target_rms = 0, process_rms = 0;
    std::thread other([&] { target_rms = endpoint_loopback(target_device.Get(), 2500); });
    process_rms = process_loopback(pi.dwProcessId, 2500);
    other.join();
    wprintf(L"RMS process loopback of child: %.4f  (tone alone: 0.0354)\n", process_rms);
    wprintf(L"RMS loopback of target endpoint: %.4f\n", target_rms);

    HRESULT cleared = route(policy.Get(), pi.dwProcessId, L"");
    wprintf(L"route cleared hr=0x%08lx\n", (unsigned long)cleared);
    WaitForSingleObject(pi.hProcess, 15000);
    return 0;
}
