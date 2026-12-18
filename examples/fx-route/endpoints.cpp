// FX route experiment: lists active render endpoints and marks the defaults.
// Read-only. Build: examples/fx-route/build.cmd endpoints
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <cstdio>
#include <string>
using Microsoft::WRL::ComPtr;

static std::wstring default_id(IMMDeviceEnumerator *e, ERole role) {
    ComPtr<IMMDevice> d;
    LPWSTR id = nullptr;
    if (FAILED(e->GetDefaultAudioEndpoint(eRender, role, &d)) || FAILED(d->GetId(&id))) return L"";
    std::wstring s = id;
    CoTaskMemFree(id);
    return s;
}

int main() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<IMMDeviceEnumerator> e;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e)))) return 1;
    auto console = default_id(e.Get(), eConsole), media = default_id(e.Get(), eMultimedia);
    ComPtr<IMMDeviceCollection> all;
    e->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &all);
    UINT n = 0;
    all->GetCount(&n);
    for (UINT i = 0; i < n; i++) {
        ComPtr<IMMDevice> d;
        ComPtr<IPropertyStore> p;
        LPWSTR id = nullptr;
        PROPVARIANT name;
        PropVariantInit(&name);
        all->Item(i, &d);
        d->GetId(&id);
        d->OpenPropertyStore(STGM_READ, &p);
        p->GetValue(PKEY_Device_FriendlyName, &name);
        wprintf(L"%s%s %s\n    %s\n", console == id ? L"[console]" : L"", media == id ? L"[media]" : L"",
                name.vt == VT_LPWSTR ? name.pwszVal : L"?", id);
        PropVariantClear(&name);
        CoTaskMemFree(id);
    }
    return 0;
}
