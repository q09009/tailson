// SPDX-License-Identifier: GPLv3-or-later
#include "LanDiscovery.h"
#include "TailscaleStatus.h"

#if JUCE_ANDROID
 #include "juce_core/native/juce_BasicNativeHeaders.h"
 #include "juce_core/native/juce_JNIHelpers_android.h"

namespace {
void JNICALL audioBecomingNoisy(JNIEnv*, jclass) { tailsoncale::LanDiscovery::noisy = true; }
}

namespace juce {
 #define JNI_CLASS_MEMBERS(METHOD, STATICMETHOD, FIELD, STATICFIELD, CALLBACK) \
    CALLBACK (::audioBecomingNoisy, "onNoisy", "()V") \
    STATICMETHOD (notificationSettings, "notificationSettings", "(Landroid/content/Context;Z)Z") \
    STATICMETHOD (captureNotice, "captureNotice", "(Landroid/content/Context;Z)V") \
    STATICMETHOD (network, "network", "(Landroid/content/Context;Landroid/app/Activity;ZZI)I") \
    STATICMETHOD (poll, "poll", "(Landroid/content/Context;I)Ljava/lang/String;") \
    STATICMETHOD (stop, "stop", "()V")
 DECLARE_JNI_CLASS (TailsonNearbyDevices, "com/sonosaurus/sonobus/NearbyDevices")
 #undef JNI_CLASS_MEMBERS
}
#endif

namespace tailsoncale {

juce::StringArray LanDiscovery::parseAddresses (const juce::String& lines)
{
    juce::StringArray out;
    for (auto a : juce::StringArray::fromLines (lines))
    {
        a = a.trim();
        if (TailscaleStatus::isTailscaleAddress (a)) out.addIfNotAlreadyThere (a);
    }
    return out;
}

#if JUCE_ANDROID

bool LanDiscovery::notificationSettings(bool open)
{
    auto* env = juce::getEnv();
    auto context = juce::getAppContext();
    if (!env || !context.get()) return false;
    auto enabled = env->CallStaticBooleanMethod(juce::TailsonNearbyDevices,
        juce::TailsonNearbyDevices.notificationSettings, context.get(), (jboolean)open);
    if (!env->ExceptionCheck()) return enabled;
    env->ExceptionClear();
    return false;
}

void LanDiscovery::captureNotice(bool visible)
{
    auto* env = juce::getEnv();
    auto context = juce::getAppContext();
    if (!env || !context.get()) return;
    env->CallStaticVoidMethod(juce::TailsonNearbyDevices, juce::TailsonNearbyDevices.captureNotice,
                              context.get(), (jboolean)visible);
    if (env->ExceptionCheck()) env->ExceptionClear();
}
bool LanDiscovery::isSupported() { return true; }

LanDiscovery::Network LanDiscovery::network(bool manualSession, bool canPrompt, int warningMB)
{
    auto* env = juce::getEnv();
    auto context = juce::getAppContext();
    if (env == nullptr || context.get() == nullptr) return unknown;
    auto activity = juce::getCurrentActivity();
    const auto value = env->CallStaticIntMethod (juce::TailsonNearbyDevices,
                                                 juce::TailsonNearbyDevices.network, context.get(),
                                                 activity.get(), (jboolean) manualSession,
                                                 (jboolean) canPrompt, (jint) warningMB);
    if (! env->ExceptionCheck()) return static_cast<Network>(value);
    env->ExceptionClear();
    return unknown;
}

juce::StringArray LanDiscovery::poll (int port)
{
    auto* env = juce::getEnv();
    auto context = juce::getAppContext();
    if (env == nullptr || context.get() == nullptr) return {};

    juce::LocalRef<jstring> result ((jstring) env->CallStaticObjectMethod (juce::TailsonNearbyDevices,
                                                                           juce::TailsonNearbyDevices.poll,
                                                                           context.get(), (jint) port));
    if (env->ExceptionCheck())
    {
        env->ExceptionClear();
        return {};
    }
    return parseAddresses (result.get() != nullptr ? juce::juceString (result.get()) : juce::String());
}

void LanDiscovery::stop()
{
    if (auto* env = juce::getEnv())
    {
        env->CallStaticVoidMethod (juce::TailsonNearbyDevices, juce::TailsonNearbyDevices.stop);
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
}

#else

void LanDiscovery::captureNotice(bool) {}
bool LanDiscovery::notificationSettings(bool) { return false; }
bool LanDiscovery::isSupported() { return false; }
LanDiscovery::Network LanDiscovery::network(bool, bool, int) { return ethernet; }
juce::StringArray LanDiscovery::poll (int) { return {}; }
void LanDiscovery::stop() {}

#endif

} // namespace tailsoncale
