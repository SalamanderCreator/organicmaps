#include "app/organicmaps/sdk/Framework.hpp"
#include "app/organicmaps/sdk/core/jni_helper.hpp"

#include "map/poi_notes.hpp"

// Maps&Fly: own notes and thumbs on map points, see PoiNotes.java. All calls run on the UI thread.
namespace
{
PoiNotes::Note MakeNote(JNIEnv * env, jstring text, jint thumb)
{
  return {jni::ToNativeString(env, text), static_cast<PoiNotes::Thumb>(thumb > 0 ? 1 : thumb < 0 ? -1 : 0)};
}
}  // namespace

extern "C"
{
JNIEXPORT jstring Java_app_organicmaps_sdk_maplayer_PoiNotes_nativeGetSelectedText(JNIEnv * env, jclass)
{
  auto const note = frm()->GetSelectedPoiNote();
  return note ? jni::ToJavaString(env, note->m_text) : nullptr;
}

JNIEXPORT jint Java_app_organicmaps_sdk_maplayer_PoiNotes_nativeGetSelectedThumb(JNIEnv *, jclass)
{
  auto const note = frm()->GetSelectedPoiNote();
  return note ? static_cast<jint>(note->m_thumb) : 0;
}

JNIEXPORT jboolean Java_app_organicmaps_sdk_maplayer_PoiNotes_nativeSetSelected(JNIEnv * env, jclass, jstring text,
                                                                                jint thumb)
{
  if (!frm()->GetSelectedPoiNote())
    return JNI_FALSE;
  frm()->SetSelectedPoiNote(MakeNote(env, text, thumb));
  return JNI_TRUE;
}

JNIEXPORT jstring Java_app_organicmaps_sdk_maplayer_PoiNotes_nativeGetSiteText(JNIEnv * env, jclass, jstring siteId)
{
  return jni::ToJavaString(env, frm()->GetFlightSiteNote(jni::ToNativeString(env, siteId)).m_text);
}

JNIEXPORT jint Java_app_organicmaps_sdk_maplayer_PoiNotes_nativeGetSiteThumb(JNIEnv * env, jclass, jstring siteId)
{
  return static_cast<jint>(frm()->GetFlightSiteNote(jni::ToNativeString(env, siteId)).m_thumb);
}

JNIEXPORT void Java_app_organicmaps_sdk_maplayer_PoiNotes_nativeSetSite(JNIEnv * env, jclass, jstring siteId,
                                                                        jdouble lat, jdouble lon, jstring name,
                                                                        jstring text, jint thumb)
{
  frm()->SetFlightSiteNote(jni::ToNativeString(env, siteId), {lat, lon}, jni::ToNativeString(env, name),
                           MakeNote(env, text, thumb));
}
}  // extern "C"
