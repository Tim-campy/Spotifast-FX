// FX route experiment: makes a render endpoint the default for every role.
// Usage: setdefault <endpoint id>. Uses IPolicyConfig, undocumented but
// unchanged since Vista (the same interface Windows' Sound panel uses).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmreg.h>
#include <mmdeviceapi.h>
#include <initializer_list>
#include <cstdio>

struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, WAVEFORMATEX **) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, INT, WAVEFORMATEX **) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, WAVEFORMATEX *, WAVEFORMATEX *) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR, INT, PINT64, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR, const void *, PROPVARIANT *) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR, const void *, PROPVARIANT *) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR, ERole) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR, INT) = 0;
};
static const CLSID CLSID_PolicyConfig = {0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};

int wmain(int argc, wchar_t **argv) {
    if (argc != 2) { fwprintf(stderr, L"usage: setdefault <endpoint id>\n"); return 2; }
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IPolicyConfig *policy = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_PolicyConfig, nullptr, CLSCTX_ALL, __uuidof(IPolicyConfig), (void **)&policy);
    for (ERole role : {eConsole, eMultimedia, eCommunications})
        if (SUCCEEDED(hr)) hr = policy->SetDefaultEndpoint(argv[1], role);
    wprintf(L"hr=0x%08lx\n", (unsigned long)hr);
    return FAILED(hr);
}
