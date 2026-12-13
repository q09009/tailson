// SPDX-License-Identifier: GPLv3-or-later
#include "OutputDeviceMonitor.h"

#if JUCE_WINDOWS
 #include <windows.h>
 #include <objbase.h>
 #include <mmdeviceapi.h>
 #include <propsys.h>
 #pragma comment (lib, "ole32.lib")
#elif JUCE_ANDROID
 #include "juce_core/native/juce_BasicNativeHeaders.h"
 #include "juce_core/native/juce_JNIHelpers_android.h"

namespace juce {
 #define JNI_CLASS_MEMBERS(METHOD, STATICMETHOD, FIELD, STATICFIELD, CALLBACK) \
    STATICMETHOD (describeHeadphones, "describeHeadphones", "(Landroid/content/Context;)Ljava/lang/String;")
 DECLARE_JNI_CLASS (TailsonAudioOutputs, "com/sonosaurus/sonobus/AudioOutputs")
 #undef JNI_CLASS_MEMBERS
}
#endif

namespace tailsoncale {

#if JUCE_WINDOWS
namespace {
    // spelled out here so no INITGUID / extra import library is needed
    const PROPERTYKEY keyFriendlyName  { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };
    const PROPERTYKEY keyDeviceDesc    { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 2 };
    const PROPERTYKEY keyEnumerator    { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 24 };
    const PROPERTYKEY keyInterfaceName { { 0xb3f8fa53, 0x0004, 0x438e, { 0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc } }, 6 };
    const PROPERTYKEY keyFormFactor    { { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 0 };

    constexpr UINT formFactorHeadphones = 3, formFactorHeadset = 5;

    juce::String readString (IPropertyStore* store, const PROPERTYKEY& key)
    {
        PROPVARIANT v;
        PropVariantInit (&v);
        juce::String s;
        if (SUCCEEDED (store->GetValue (key, &v)) && v.vt == VT_LPWSTR && v.pwszVal != nullptr)
            s = juce::String (v.pwszVal);
        PropVariantClear (&v);
        return s;
    }

    UINT readUInt (IPropertyStore* store, const PROPERTYKEY& key, UINT fallback)
    {
        PROPVARIANT v;
        PropVariantInit (&v);
        UINT r = fallback;
        if (SUCCEEDED (store->GetValue (key, &v)) && v.vt == VT_UI4)
            r = v.ulVal;
        PropVariantClear (&v);
        return r;
    }

    template <typename T> struct ComPtr
    {
        T* p = nullptr;
        ~ComPtr() { if (p != nullptr) p->Release(); }
        T** operator&() { return &p; }
        T* operator->() const { return p; }
    };
}

LocalOutputState queryLocalOutput()
{
    LocalOutputState st;
    st.supported = true;

    const HRESULT init = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED);
    {
        ComPtr<IMMDeviceEnumerator> enumerator;
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> store;
        if (SUCCEEDED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                         __uuidof (IMMDeviceEnumerator), (void**) &enumerator))
            && SUCCEEDED (enumerator->GetDefaultAudioEndpoint (eRender, eConsole, &device))
            && SUCCEEDED (device->OpenPropertyStore (STGM_READ, &store)))
        {
            // JUCE's WASAPI backend names devices by their friendly name
            st.defaultOutputName = readString (store.p, keyFriendlyName);

            const auto enumeratorName = readString (store.p, keyEnumerator).toUpperCase();
            const auto formFactor = readUInt (store.p, keyFormFactor, 0xffffffffu);
            st.bluetooth = enumeratorName.startsWith ("BTH");
            st.headphones = st.bluetooth || formFactor == formFactorHeadphones || formFactor == formFactorHeadset;

            if (st.headphones)
            {
                // the device itself ("Galaxy Buds2 Pro") is in the interface name, the endpoint
                // description is generic ("Headphones")
                st.headphonesName = readString (store.p, keyInterfaceName);
                if (st.headphonesName.isEmpty()) st.headphonesName = readString (store.p, keyDeviceDesc);
            }
        }
    }
    if (SUCCEEDED (init)) CoUninitialize();
    return st;
}

#elif JUCE_ANDROID

LocalOutputState queryLocalOutput()
{
    LocalOutputState st;
    auto* env = juce::getEnv();
    auto context = juce::getAppContext();
    if (env == nullptr || context.get() == nullptr) return st;

    juce::LocalRef<jstring> result ((jstring) env->CallStaticObjectMethod (juce::TailsonAudioOutputs,
                                                                           juce::TailsonAudioOutputs.describeHeadphones,
                                                                           context.get()));
    if (env->ExceptionCheck())
    {
        env->ExceptionClear();
        return st;
    }

    // "" = no headphones, otherwise "<b|w>\t<name>" (b = Bluetooth, w = wired / USB)
    st.supported = true;
    const auto s = result.get() != nullptr ? juce::juceString (result.get()) : juce::String();
    if (s.length() >= 2 && s[1] == '\t')
    {
        st.headphones = true;
        st.bluetooth = s[0] == 'b';
        st.headphonesName = s.substring (2).substring (0, 64);
    }
    return st;
}

#else

LocalOutputState queryLocalOutput()
{
    return {};
}

#endif

} // namespace tailsoncale
