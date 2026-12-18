/*
 * Spotifast FX's driver actions (packaging/windows/spotifast-fx.wxs): FxSound's
 * fxvad virtual audio driver goes in with the program, and leaves with it
 * only when this package put it there and FxSound itself is not installed.
 *
 * - FindFxDriver (immediate): FXVADPRESENT=1 when the device already exists,
 *   so it is never installed over or downgraded.
 * - RememberDefaultOutput (immediate, the user's): the default output now.
 * - InstallFxDriver (deferred, elevated): fxdevcon64 install; on success it
 *   records that this package owns the driver. A failure never fails the
 *   install: the program works without the FX route.
 * - RestoreDefaultOutput (deferred, the user's): Windows makes a new audio
 *   device the default; this puts the one from before back.
 * - RemoveFxDriver (deferred, elevated): only an owned driver, removed with
 *   its device and taken out of the driver store by pnputil.
 *
 * build-fx-msi.py compiles it into the package's custom-action library.
 */

#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <msi.h>
#include <msiquery.h>
#include <setupapi.h>
#include <newdev.h>
#include <devpkey.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

/* C gets these GUIDs from no library: define them here. */
DEFINE_GUID(CLSID_MMDeviceEnumerator, 0xbcde0395, 0xe52f, 0x467c, 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e);
DEFINE_GUID(IID_IMMDeviceEnumerator, 0xa95664d2, 0x9614, 0x4f35, 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6);

#define HARDWARE_ID L"Root\\FXVAD"
#define OWNED_KEY L"SOFTWARE\\Spotifast FX\\Driver"
#define OWNED_VALUE L"InstalledByThisPackage"

static void say(MSIHANDLE install, const wchar_t *format, ...)
{
    wchar_t text[1024];
    va_list arguments;
    va_start(arguments, format);
    _vsnwprintf_s(text, _countof(text), _TRUNCATE, format, arguments);
    va_end(arguments);
    MSIHANDLE record = MsiCreateRecord(1);
    if (!record)
        return;
    MsiRecordSetStringW(record, 0, L"Spotifast FX: [1]");
    MsiRecordSetStringW(record, 1, text);
    MsiProcessMessage(install, INSTALLMESSAGE_INFO, record);
    MsiCloseHandle(record);
}

/* A property, or CustomActionData in a deferred action; free() it. */
static wchar_t *property(MSIHANDLE install, const wchar_t *name)
{
    DWORD length = 0;
    wchar_t empty[1] = L"";
    if (MsiGetPropertyW(install, name, empty, &length) != ERROR_MORE_DATA)
        return _wcsdup(L"");
    length++;
    wchar_t *value = calloc(length, sizeof *value);
    if (value && MsiGetPropertyW(install, name, value, &length) != ERROR_SUCCESS) {
        free(value);
        value = NULL;
    }
    return value;
}

/* Whether a hardware-id list (REG_MULTI_SZ) names the fxvad device. */
static BOOL names_fxvad(const wchar_t *ids)
{
    for (; ids && *ids; ids += wcslen(ids) + 1)
        if (_wcsicmp(ids, HARDWARE_ID) == 0)
            return TRUE;
    return FALSE;
}

/* A device's INF in the driver store (oemNN.inf), or "" without a driver. */
static void driver_inf(HDEVINFO devices, SP_DEVINFO_DATA *device, wchar_t *inf, DWORD inf_length)
{
    DEVPROPTYPE type = 0;
    inf[0] = 0;
    if (!SetupDiGetDevicePropertyW(devices, device, &DEVPKEY_Device_DriverInfPath, &type, (BYTE *)inf,
            inf_length * sizeof *inf, NULL, 0) || type != DEVPROP_TYPE_STRING)
        inf[0] = 0;
}

/*
 * Visits every fxvad device node. A node can outlive its driver (pnputil
 * /delete-driver /uninstall leaves it), so `inf` is "" for such a node.
 * The visitor returns FALSE to stop.
 */
typedef BOOL (*visitor)(HDEVINFO, SP_DEVINFO_DATA *, const wchar_t *inf, void *);
static void each_device(visitor visit, void *context)
{
    HDEVINFO devices = SetupDiGetClassDevsW(NULL, NULL, NULL, DIGCF_ALLCLASSES);
    if (devices == INVALID_HANDLE_VALUE)
        return;
    SP_DEVINFO_DATA device = {sizeof device};
    for (DWORD i = 0; SetupDiEnumDeviceInfo(devices, i, &device); i++) {
        wchar_t ids[1024] = {0}, inf[MAX_PATH];
        if (!SetupDiGetDeviceRegistryPropertyW(devices, &device, SPDRP_HARDWAREID, NULL, (BYTE *)ids,
                sizeof ids - 2 * sizeof(wchar_t), NULL) || !names_fxvad(ids))
            continue;
        driver_inf(devices, &device, inf, _countof(inf));
        if (!visit(devices, &device, inf, context))
            break;
    }
    SetupDiDestroyDeviceInfoList(devices);
}

static BOOL first_with_driver(HDEVINFO devices, SP_DEVINFO_DATA *device, const wchar_t *inf, void *found)
{
    (void)devices;
    (void)device;
    if (!*inf)
        return TRUE;
    wcscpy_s((wchar_t *)found, MAX_PATH, inf);
    return FALSE;
}

/* The installed fxvad driver's store INF in `inf` (MAX_PATH), if there is one. */
static BOOL find_device(wchar_t *inf)
{
    wchar_t found[MAX_PATH] = L"";
    each_device(first_with_driver, found);
    if (inf)
        wcscpy_s(inf, MAX_PATH, found);
    return found[0] != 0;
}

struct removal {
    MSIHANDLE install;
    BOOL all;
};

static BOOL remove_node(HDEVINFO devices, SP_DEVINFO_DATA *device, const wchar_t *inf, void *context)
{
    struct removal *removal = context;
    if (removal->all || !*inf) {
        BOOL reboot = FALSE;
        BOOL removed = DiUninstallDevice(NULL, devices, device, 0, &reboot);
        say(removal->install, L"fxvad device node %s%s", removed ? L"removed" : L"not removed",
            reboot ? L" (after a restart)" : L"");
    }
    return TRUE;
}

/* Removes fxvad device nodes: every one, or only those left without a driver. */
static void remove_nodes(MSIHANDLE install, BOOL all)
{
    struct removal removal = {install, all};
    each_device(remove_node, &removal);
}

/* Runs a command line hidden and waits; returns its exit code or -1. */
static DWORD run(wchar_t *command, const wchar_t *folder)
{
    STARTUPINFOW startup = {sizeof startup};
    PROCESS_INFORMATION process;
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    if (!CreateProcessW(NULL, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, folder, &startup, &process))
        return (DWORD)-1;
    DWORD code = (DWORD)-1;
    if (WaitForSingleObject(process.hProcess, 120000) == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code;
}

/* "[INSTALLFOLDER]driver\" with fxdevcon64 `arguments`. */
static DWORD fxdevcon(const wchar_t *folder, const wchar_t *arguments)
{
    wchar_t drivers[MAX_PATH + 16], command[3 * MAX_PATH];
    swprintf_s(drivers, _countof(drivers), L"%sdriver\\", folder);
    swprintf_s(command, _countof(command), L"\"%sfxdevcon64.exe\" %s", drivers, arguments);
    return run(command, drivers);
}

__declspec(dllexport) UINT __stdcall FindFxDriver(MSIHANDLE install)
{
    BOOL present = find_device(NULL);
    MsiSetPropertyW(install, L"FXVADPRESENT", present ? L"1" : L"");
    say(install, L"fxvad device %s", present ? L"present" : L"absent");
    return ERROR_SUCCESS;
}

__declspec(dllexport) UINT __stdcall InstallFxDriver(MSIHANDLE install)
{
    wchar_t *folder = property(install, L"CustomActionData");
    if (!folder || !*folder) {
        free(folder);
        return ERROR_SUCCESS;
    }
    /* A node an earlier removal left behind would stay beside the new one. */
    remove_nodes(install, FALSE);
    wchar_t arguments[2 * MAX_PATH];
    swprintf_s(arguments, _countof(arguments), L"install \"%sdriver\\fxvad.inf\" root\\fxvad", folder);
    DWORD code = fxdevcon(folder, arguments);
    BOOL installed = find_device(NULL);
    say(install, L"fxdevcon64 install exited %ld; device %s", (long)code, installed ? L"present" : L"absent");
    if (installed) {
        HKEY key;
        DWORD one = 1;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, OWNED_KEY, 0, NULL, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, NULL, &key,
                NULL) == ERROR_SUCCESS) {
            RegSetValueExW(key, OWNED_VALUE, 0, REG_DWORD, (const BYTE *)&one, sizeof one);
            RegCloseKey(key);
        }
    }
    free(folder);
    return ERROR_SUCCESS;
}

__declspec(dllexport) UINT __stdcall RemoveFxDriver(MSIHANDLE install)
{
    wchar_t *folder = property(install, L"CustomActionData");
    DWORD owned = 0, size = sizeof owned;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, OWNED_KEY, OWNED_VALUE, RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6464KEY, NULL,
            &owned, &size) != ERROR_SUCCESS || owned != 1) {
        say(install, L"the fxvad driver was not installed by this package; kept");
        free(folder);
        return ERROR_SUCCESS;
    }
    /*
     * pnputil removes the device and its package from the driver store
     * together. fxdevcon64's "remove root\fxvad" fails on x64 (2026-12-18).
     * Only a store INF (oemNN.inf): never a path anything else gave.
     */
    wchar_t inf[MAX_PATH] = L"";
    if (find_device(inf) && _wcsnicmp(inf, L"oem", 3) == 0 && !wcschr(inf, L'\\')
        && !wcschr(inf, L'"')) {
        wchar_t command[2 * MAX_PATH], system[MAX_PATH];
        GetSystemDirectoryW(system, MAX_PATH);
        swprintf_s(command, _countof(command), L"\"%s\\pnputil.exe\" /delete-driver %s /uninstall", system, inf);
        DWORD code = run(command, system);
        say(install, L"pnputil /delete-driver %s /uninstall exited %ld; device %s", inf, (long)code,
            find_device(NULL) ? L"still present" : L"gone");
    }
    remove_nodes(install, TRUE);
    RegDeleteKeyExW(HKEY_LOCAL_MACHINE, OWNED_KEY, KEY_WOW64_64KEY, 0);
    free(folder);
    return ERROR_SUCCESS;
}

/* Whether an endpoint is fxvad: FxSound names the adapter, not the endpoint. */
static BOOL is_fxvad(IMMDevice *device)
{
    IPropertyStore *store = NULL;
    PROPVARIANT name;
    PropVariantInit(&name);
    BOOL found = SUCCEEDED(IMMDevice_OpenPropertyStore(device, STGM_READ, &store))
        && SUCCEEDED(IPropertyStore_GetValue(store, &PKEY_DeviceInterface_FriendlyName, &name))
        && name.vt == VT_LPWSTR
        && (wcscmp(name.pwszVal, L"FxSound Audio Enhancer") == 0 || wcscmp(name.pwszVal, L"DFX Audio Enhancer") == 0);
    PropVariantClear(&name);
    if (store)
        IPropertyStore_Release(store);
    return found;
}

/* The default output's id (CoTaskMemFree it), and whether it is fxvad. */
static wchar_t *default_output(IMMDeviceEnumerator *devices, BOOL *fxvad)
{
    IMMDevice *device = NULL;
    wchar_t *id = NULL;
    *fxvad = FALSE;
    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(devices, eRender, eMultimedia, &device)))
        return NULL;
    if (FAILED(IMMDevice_GetId(device, &id)))
        id = NULL;
    *fxvad = is_fxvad(device);
    IMMDevice_Release(device);
    return id;
}

__declspec(dllexport) UINT __stdcall RememberDefaultOutput(MSIHANDLE install)
{
    BOOL com = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED));
    IMMDeviceEnumerator *devices = NULL;
    if (SUCCEEDED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator,
            (void **)&devices))) {
        BOOL fxvad;
        wchar_t *id = default_output(devices, &fxvad);
        if (id && !fxvad) {
            MsiSetPropertyW(install, L"FXPREVIOUSOUTPUT", id);
            say(install, L"default output before: %s", id);
        }
        CoTaskMemFree(id);
        IMMDeviceEnumerator_Release(devices);
    }
    if (com)
        CoUninitialize();
    return ERROR_SUCCESS;
}

/*
 * Windows' default-endpoint control, the one the Sound settings use:
 * IPolicyConfig, undocumented but unchanged since Vista.
 */
typedef struct PolicyConfig PolicyConfig;
typedef struct {
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(PolicyConfig *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(PolicyConfig *);
    ULONG(STDMETHODCALLTYPE *Release)(PolicyConfig *);
    void *unused[10]; /* GetMixFormat to SetPropertyValue */
    HRESULT(STDMETHODCALLTYPE *SetDefaultEndpoint)(PolicyConfig *, const wchar_t *, ERole);
} PolicyConfigVtbl;
struct PolicyConfig {
    const PolicyConfigVtbl *lpVtbl;
};
DEFINE_GUID(CLSID_PolicyConfig, 0x870af99c, 0x171d, 0x4f9e, 0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9);
DEFINE_GUID(IID_PolicyConfig, 0xf8679f50, 0x850a, 0x41cf, 0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8);

__declspec(dllexport) UINT __stdcall RestoreDefaultOutput(MSIHANDLE install)
{
    wchar_t *previous = property(install, L"CustomActionData");
    if (!previous || !*previous) {
        free(previous);
        return ERROR_SUCCESS;
    }
    BOOL com = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED));
    IMMDeviceEnumerator *devices = NULL;
    if (SUCCEEDED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator,
            (void **)&devices))) {
        /* The new device takes the default a moment after it appears. */
        for (int tries = 0; tries < 30; tries++) {
            BOOL fxvad;
            wchar_t *id = default_output(devices, &fxvad);
            CoTaskMemFree(id);
            if (fxvad) {
                PolicyConfig *policy = NULL;
                HRESULT result = CoCreateInstance(&CLSID_PolicyConfig, NULL, CLSCTX_ALL, &IID_PolicyConfig,
                    (void **)&policy);
                /* The roles Windows hands a new device; calls keep theirs. */
                for (ERole role = eConsole; SUCCEEDED(result) && role <= eMultimedia; role++)
                    result = policy->lpVtbl->SetDefaultEndpoint(policy, previous, role);
                if (policy)
                    policy->lpVtbl->Release(policy);
                say(install, L"default output put back to %s (0x%08lx)", previous, (unsigned long)result);
                break;
            }
            Sleep(500);
        }
        IMMDeviceEnumerator_Release(devices);
    }
    if (com)
        CoUninitialize();
    free(previous);
    return ERROR_SUCCESS;
}
