#include "app/organicmaps/sdk/Framework.hpp"
#include "app/organicmaps/sdk/core/jni_helper.hpp"

#include "flight/flight_computer.hpp"
#include "flight/igc_reader.hpp"

#include <cmath>
#include <string>
#include <vector>

// Maps&Fly E2: the XCSoar flight computer, see FlightComputer.java.
extern "C"
{
JNIEXPORT jstring Java_app_organicmaps_sdk_flight_FlightComputer_nativeGetStateText(JNIEnv * env, jclass)
{
  std::string text;
  for (auto const & line : flight::FormatFlightState(frm()->GetFlightState()))
  {
    if (!text.empty())
      text += '\n';
    text += line;
  }
  return jni::ToJavaString(env, text);
}

JNIEXPORT jboolean Java_app_organicmaps_sdk_flight_FlightComputer_nativeIsFlying(JNIEnv *, jclass)
{
  return frm()->GetFlightState().m_flying ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void Java_app_organicmaps_sdk_flight_FlightComputer_nativeResetFlight(JNIEnv *, jclass)
{
  frm()->ResetFlight();
}

JNIEXPORT jdoubleArray Java_app_organicmaps_sdk_flight_FlightComputer_nativeReadIgc(JNIEnv * env, jclass,
                                                                                    jstring content)
{
  auto const fixes = flight::ReadIgc(jni::ToNativeString(env, content));
  std::vector<jdouble> values;
  values.reserve(fixes.size() * 4);
  for (auto const & fix : fixes)
  {
    values.push_back(fix.m_timestamp);
    values.push_back(fix.m_lat);
    values.push_back(fix.m_lon);
    values.push_back(fix.m_altitudeMsl ? *fix.m_altitudeMsl : NAN);
  }
  jdoubleArray array = env->NewDoubleArray(static_cast<jsize>(values.size()));
  env->SetDoubleArrayRegion(array, 0, static_cast<jsize>(values.size()), values.data());
  return array;
}
}  // extern "C"
