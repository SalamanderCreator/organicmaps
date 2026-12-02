#include "app/organicmaps/sdk/Framework.hpp"
#include "app/organicmaps/sdk/core/jni_helper.hpp"

#include "map/watersport_layer.hpp"

#include "geometry/mercator.hpp"

// Maps&Fly: the Wassersport overlay, see WatersportLayer.java. All calls run on the UI thread.
extern "C"
{
JNIEXPORT void Java_app_organicmaps_sdk_maplayer_WatersportLayer_nativeSetEnabled(JNIEnv *, jclass, jboolean enabled)
{
  frm()->SetWatersportLayerEnabled(static_cast<bool>(enabled));
}

JNIEXPORT jboolean Java_app_organicmaps_sdk_maplayer_WatersportLayer_nativeIsEnabled(JNIEnv *, jclass)
{
  return static_cast<jboolean>(frm()->IsWatersportLayerEnabled());
}

JNIEXPORT void Java_app_organicmaps_sdk_maplayer_WatersportLayer_nativeSetHidden(JNIEnv *, jclass, jboolean hidden)
{
  frm()->SetWatersportLayerHidden(static_cast<bool>(hidden));
}

// void onPlaceTapped(int type, String name, String label, String info, String osmId, double lat, double lon);
JNIEXPORT void Java_app_organicmaps_sdk_maplayer_WatersportLayer_nativeSetListener(JNIEnv *, jclass, jobject listener)
{
  auto const ref = jni::make_global_ref(listener);
  frm()->SetWatersportTapFn([ref](WatersportLayer::Point const & point)
  {
    JNIEnv * env = jni::GetEnv();
    auto const latLon = mercator::ToLatLon(point.m_point);
    jni::TScopedLocalRef name(env, jni::ToJavaString(env, point.m_name));
    jni::TScopedLocalRef label(env, jni::ToJavaString(env, point.m_label));
    jni::TScopedLocalRef info(env, jni::ToJavaString(env, point.m_info));
    jni::TScopedLocalRef osmId(env, jni::ToJavaString(env, point.m_osmId));
    jmethodID const method = jni::GetMethodID(
        env, *ref, "onPlaceTapped", "(ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;DD)V");
    env->CallVoidMethod(*ref, method, static_cast<jint>(point.m_type), name.get(), label.get(), info.get(), osmId.get(),
                        latLon.m_lat, latLon.m_lon);
  });
}
}  // extern "C"
