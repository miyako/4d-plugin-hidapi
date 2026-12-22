#define main string_ownership_main
#define PluginMain unused_string_plugin_main
#include "string_ownership.cpp"
#undef PluginMain
#undef main

#include "4DPlugin-HIDAPI.h"
#include <atomic>

extern std::map<uint32_t, hid_device *> hid_devices;
extern std::atomic<bool> is_libhidusb_ready;

static bool failAllocation;
static bool failOutputLock;
static bool failOutputUnlock;
static bool nullEmptyAllocation;
static bool pendingAllocationFailure;
static bool pendingLockFailure;
static bool pendingUnlockFailure;
static bool pendingNullEmpty;
static PA_Handle outputHandle;
static int transferStatus;
static int transferCalls;

static void blobEngine(short selector, EngineBlock *eb) {
    if (selector == EX_GET_INFORMATION) {
        eb->fError = eER_NoErr;
        eb->fParam2 = 0x1630;
        return;
    }
    if (selector == EX_EXECUTE_COMMAND_BY_ID && eb->fParam1 == 1471) {
        PA_SetObjectVariable(static_cast<PA_Variable *>(eb->fPtr2), reference());
        eb->fError = eER_NoErr;
        return;
    }
    if (selector == EX_HANDLE_MANAGER && eb->fParam1 == 1) {
        if (failAllocation) {
            eb->fHandle = nullptr;
            eb->fError = 1;
            return;
        }
        if (nullEmptyAllocation && eb->fParam2 == 0) {
            eb->fHandle = nullptr;
            eb->fError = eER_NoErr;
            return;
        }
        engine(selector, eb);
        outputHandle = eb->fHandle;
        return;
    }
    if (selector == EX_HANDLE_MANAGER && eb->fParam1 == 5 &&
        failOutputLock && eb->fHandle == outputHandle) {
        eb->fParam3 = 0;
        eb->fError = 1;
        return;
    }
    if (selector == EX_HANDLE_MANAGER && eb->fParam1 == 6 &&
        failOutputUnlock && eb->fHandle == outputHandle) {
        eb->fError = 1;
        return;
    }
    engine(selector, eb);
}

extern "C" int hid_read(hid_device *, unsigned char *data, size_t length) {
    ++transferCalls;
    if (transferStatus > 0) {
        assert(length >= 2);
        data[0] = 0x12;
        data[1] = 0x34;
    }
    failAllocation = pendingAllocationFailure;
    failOutputLock = pendingLockFailure;
    failOutputUnlock = pendingUnlockFailure;
    nullEmptyAllocation = pendingNullEmpty;
    outputHandle = nullptr;
    return transferStatus;
}

extern "C" int hid_read_timeout(hid_device *device, unsigned char *data, size_t length, int) {
    return hid_read(device, data, length);
}

extern "C" int hid_get_feature_report(hid_device *device, unsigned char *data, size_t length) {
    assert(length && data[0] == 0x42);
    return hid_read(device, data, length);
}

extern "C" const wchar_t *hid_error(hid_device *) {
    return L"transfer failed";
}

static void runCommand(bool feature, int status, bool allocationFailure,
                       bool lockFailure, bool unlockFailure, bool nullEmpty) {
    int id = 1, timeout = 0;
    PA_Handle original = PA_NewHandle(3);
    memcpy(*original, "\x42\x55\x66", 3);
    PA_Handle blob = original;
    BytePtr args[] = {reinterpret_cast<BytePtr>(&id), reinterpret_cast<BytePtr>(&blob),
                      reinterpret_cast<BytePtr>(&timeout)};
    PA_ObjectRef result = nullptr;
    PluginBlock params = {args, &result, nullptr};
    outputHandle = nullptr;
    transferStatus = status;
    transferCalls = 0;
    pendingAllocationFailure = allocationFailure;
    pendingLockFailure = lockFailure;
    pendingUnlockFailure = unlockFailure;
    pendingNullEmpty = nullEmpty;
    if (feature) hid_get_feature_report(&params);
    else hid_read(&params);
    // The parameter's original handle belongs to 4D: the plug-in must never free it.
    assert(handles.count(original));
    failAllocation = failOutputLock = failOutputUnlock = nullEmptyAllocation = false;
    pendingAllocationFailure = pendingLockFailure = pendingUnlockFailure = pendingNullEmpty = false;

    auto *r = static_cast<Reference *>(result);
    assert(transferCalls == 1);
    bool success = r->properties.at({'s','u','c','c','e','s','s'}).uValue.fBoolean;
    bool expectedSuccess = status >= 0 && !allocationFailure &&
                           !((lockFailure || unlockFailure) && status > 0);
    assert(success == expectedSuccess);
    if (!expectedSuccess) {
        assert(blob == original && handles.count(original));
        assert(memcmp(*blob, "\x42\x55\x66", 3) == 0);
        assert(!r->properties.count({'l','e','n','g','t','h'}));
        if (status >= 0)
            assert(property(r, {'e','r','r','o','r'}) ==
                   CUTF16String({'f','a','i','l','e','d',' ','t','o',' ','u','p','d','a','t','e',
                                 ' ','o','u','t','p','u','t',' ','B','L','O','B'}));
    } else {
        assert(blob != original);
        // 4D disposes of the previous BLOB once the plug-in call returns.
        PA_DisposeHandle(original);
        assert(r->properties.at({'l','e','n','g','t','h'}).uValue.fReal == status);
        if (status == 0) {
            assert(!blob || handles.at(blob) == 0);
        } else {
            assert(handles.at(blob) == 2);
            assert(memcmp(*blob, "\x12\x34", 2) == 0);
        }
    }
    if (blob) PA_DisposeHandle(blob);
    release(r);
    assert(handles.empty() && strings.empty() && references.empty());
}

static void emptyInput(bool feature, bool allocated) {
    int id = 1, timeout = 0;
    PA_Handle blob = allocated ? PA_NewHandle(0) : nullptr;
    PA_Handle original = blob;
    BytePtr args[] = {reinterpret_cast<BytePtr>(&id), reinterpret_cast<BytePtr>(&blob),
                      reinterpret_cast<BytePtr>(&timeout)};
    PA_ObjectRef result = nullptr;
    PluginBlock params = {args, &result, nullptr};
    transferCalls = 0;
    if (feature) hid_get_feature_report(&params);
    else hid_read(&params);
    auto *r = static_cast<Reference *>(result);
    assert(!transferCalls && blob == original);
    assert(!r->properties.at({'s','u','c','c','e','s','s'}).uValue.fBoolean);
    assert(property(r, {'e','r','r','o','r'}) ==
           CUTF16String({'d','a','t','a',' ','m','u','s','t',' ','c','o','n','t','a','i','n',
                         ' ','a','t',' ','l','e','a','s','t',' ','1',' ','b','y','t','e',
                         ' ','(','t','h','e',' ','r','e','p','o','r','t',' ','I','D',')'}));
    if (blob) PA_DisposeHandle(blob);
    release(r);
    assert(handles.empty() && strings.empty() && references.empty());
}

int main() {
    gCall4D = blobEngine;
    is_libhidusb_ready = true;
    hid_devices[1] = reinterpret_cast<hid_device *>(1);
    C_BLOB empty;
    const uint8_t byte = 0;
    empty.setBytes(&byte, 0);
    empty.addBytes(&byte, 0);
    assert(empty.getBytesLength() == 0);
    for (bool feature : {false, true}) {
        for (bool allocated : {false, true}) emptyInput(feature, allocated);
        runCommand(feature, 2, false, false, false, false);
        runCommand(feature, 0, false, false, false, false);
        runCommand(feature, 0, false, false, false, true);
        runCommand(feature, -1, false, false, false, false);
        runCommand(feature, 2, true, false, false, false);
        runCommand(feature, 0, true, false, false, false);
        runCommand(feature, 2, false, true, false, false);
        runCommand(feature, 2, false, false, true, false);
    }
    hid_devices.clear();
}
