#include "app/organicmaps/sdk/Framework.hpp"
#include "app/organicmaps/sdk/core/jni_helper.hpp"

#include "map/panorama_builder.hpp"

#include <vector>

// Maps&Fly: the mountain panorama, see Panorama.java. Runs on a worker thread.
namespace
{
template <typename JArray, typename T, typename SetFn>
JArray ToArray(JNIEnv * env, std::vector<T> const & values, JArray (JNIEnv::*newFn)(jsize), SetFn setFn)
{
  JArray array = (env->*newFn)(static_cast<jsize>(values.size()));
  (env->*setFn)(array, 0, static_cast<jsize>(values.size()), values.data());
  return array;
}
}  // namespace

extern "C"
{
JNIEXPORT jobject Java_app_organicmaps_sdk_panorama_Panorama_nativeCompute(JNIEnv * env, jclass, jdouble lat,
                                                                           jdouble lon, jboolean hasEyeAltitude,
                                                                           jdouble eyeAltitude)
{
  auto const & framework = *frm();
  std::optional<double> eye;
  if (hasEyeAltitude)
    eye = eyeAltitude;
  auto const result =
      panorama::Build(framework.GetDataSource(), framework.GetTerrainProvider(), ms::LatLon(lat, lon), eye);
  if (!result)
    return nullptr;

  auto const & columns = result->m_horizon.m_columns;
  std::vector<jint> starts;
  std::vector<jfloat> bottoms, angles, distances;
  std::vector<jboolean> edges;
  starts.reserve(columns.size() + 1);
  for (auto const & column : columns)
  {
    starts.push_back(static_cast<jint>(angles.size()));
    bottoms.push_back(column.m_bottom);
    for (auto const & span : column.m_spans)
    {
      angles.push_back(span.m_angle);
      distances.push_back(span.m_distance);
      edges.push_back(span.m_edgeBelow ? JNI_TRUE : JNI_FALSE);
    }
  }
  starts.push_back(static_cast<jint>(angles.size()));

  std::vector<std::string> names;
  std::vector<jfloat> peakAzimuths, peakAngles, peakDistances, peakAltitudes;
  std::vector<jdouble> peakLats, peakLons;
  for (auto const & peak : result->m_peaks)
  {
    names.push_back(peak.m_name);
    peakAzimuths.push_back(static_cast<jfloat>(peak.m_azimuth));
    peakAngles.push_back(static_cast<jfloat>(peak.m_angle));
    peakDistances.push_back(static_cast<jfloat>(peak.m_distance));
    peakAltitudes.push_back(static_cast<jfloat>(peak.m_altitude));
    peakLats.push_back(peak.m_latLon.m_lat);
    peakLons.push_back(peak.m_latLon.m_lon);
  }

  static jclass const clazz = jni::GetGlobalClassRef(env, "app/organicmaps/sdk/panorama/Panorama");
  static jmethodID const ctor = jni::GetConstructorID(env, clazz, "(FF[I[F[F[F[Z[Ljava/lang/String;[F[F[F[F[D[D)V");

  auto const floats = [&](std::vector<jfloat> const & v)
  { return ToArray<jfloatArray>(env, v, &JNIEnv::NewFloatArray, &JNIEnv::SetFloatArrayRegion); };
  auto const doubles = [&](std::vector<jdouble> const & v)
  { return ToArray<jdoubleArray>(env, v, &JNIEnv::NewDoubleArray, &JNIEnv::SetDoubleArrayRegion); };

  return env->NewObject(clazz, ctor, static_cast<jfloat>(result->m_eyeAltitude),
                        static_cast<jfloat>(result->m_horizon.m_azimuthStep),
                        ToArray<jintArray>(env, starts, &JNIEnv::NewIntArray, &JNIEnv::SetIntArrayRegion),
                        floats(bottoms), floats(angles), floats(distances),
                        ToArray<jbooleanArray>(env, edges, &JNIEnv::NewBooleanArray, &JNIEnv::SetBooleanArrayRegion),
                        jni::ToJavaStringArray(env, names), floats(peakAzimuths), floats(peakAngles),
                        floats(peakDistances), floats(peakAltitudes), doubles(peakLats), doubles(peakLons));
}
}  // extern "C"
