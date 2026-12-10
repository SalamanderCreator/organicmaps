package app.organicmaps.sdk.routing;

import androidx.annotation.NonNull;
import app.organicmaps.sdk.Router;
import app.organicmaps.sdk.settings.RoadType;
import java.util.EnumSet;
import java.util.Locale;
import java.util.Set;
import java.util.TreeSet;

public final class RoutingOptions
{
  public static void addOption(@NonNull Router router, @NonNull RoadType roadType)
  {
    nativeAddOption(router.getType(), roadType.nativeValue);
  }

  public static void removeOption(@NonNull Router router, @NonNull RoadType roadType)
  {
    nativeRemoveOption(router.getType(), roadType.nativeValue);
  }

  public static boolean hasOption(@NonNull Router router, @NonNull RoadType roadType)
  {
    return (nativeGetOptions(router.getType()) & roadType.nativeValue) != 0;
  }

  public static boolean supportsOption(@NonNull Router router, @NonNull RoadType roadType)
  {
    return (nativeGetSupportedOptions(router.getType()) & roadType.nativeValue) != 0;
  }

  public static boolean hasSettings(@NonNull Router router)
  {
    // Transit still offers global route optimization; Ruler preserves the measured point order.
    return router != Router.Ruler;
  }

  public static boolean hasAnyOptions(@NonNull Router router)
  {
    return nativeGetOptions(router.getType()) != 0;
  }

  public static boolean isRouteOptimizationEnabled()
  {
    return nativeIsRouteOptimizationEnabled();
  }

  public static void setRouteOptimizationEnabled(boolean enabled)
  {
    nativeSetRouteOptimizationEnabled(enabled);
  }

  @NonNull
  public static Set<RoadType> getActiveRoadTypes(@NonNull Router router)
  {
    Set<RoadType> roadTypes = EnumSet.noneOf(RoadType.class);
    final int mask = nativeGetOptions(router.getType());
    for (RoadType each : RoadType.values())
      if ((mask & each.nativeValue) != 0)
        roadTypes.add(each);
    return roadTypes;
  }

  // Maps&Fly: vehicle height in cm, 0 when the car routing ignores clearances.
  public static int getVehicleHeightCm()
  {
    return nativeGetVehicleHeightCm();
  }

  public static void setVehicleHeightCm(int heightCm)
  {
    nativeSetVehicleHeightCm(heightCm);
  }

  // Maps&Fly: ISO codes of all countries with a vignette, in the order of the car route stats.
  @NonNull
  public static String[] getVignetteCountries()
  {
    return nativeGetVignetteCountries().split(",");
  }

  // Maps&Fly: name of a vignette country in the language of the phone, e.g. "Österreich".
  @NonNull
  public static String getVignetteCountryName(@NonNull String code)
  {
    return new Locale("", code).getDisplayCountry();
  }

  // Maps&Fly: ISO codes of the countries with a bought vignette, e.g. "AT".
  @NonNull
  public static Set<String> getVignettes()
  {
    final Set<String> result = new TreeSet<>();
    for (String code : nativeGetVignettes().split(","))
      if (!code.isEmpty())
        result.add(code);
    return result;
  }

  public static void setVignettes(@NonNull Set<String> codes)
  {
    nativeSetVignettes(String.join(",", new TreeSet<>(codes)));
  }

  // Maps&Fly: highest speed of the car in km/h, 0 without a limit.
  public static int getMaxSpeedKmh()
  {
    return nativeGetMaxSpeedKmh();
  }

  public static void setMaxSpeedKmh(int speedKmh)
  {
    nativeSetMaxSpeedKmh(speedKmh);
  }

  // Maps&Fly: highest speed on curvy roads other than motorways in km/h, 0 without a limit.
  public static int getCurvyMaxSpeedKmh()
  {
    return nativeGetCurvyMaxSpeedKmh();
  }

  public static void setCurvyMaxSpeedKmh(int speedKmh)
  {
    nativeSetCurvyMaxSpeedKmh(speedKmh);
  }

  // Maps&Fly: per learned road class (motorway, rural, urban, curvy) the time factor and the driven seconds.
  @NonNull
  public static double[] getLearnedDriveTimes()
  {
    return nativeGetLearnedDriveTimes();
  }

  public static void resetLearnedDriveTimes()
  {
    nativeResetLearnedDriveTimes();
  }

  private RoutingOptions() {}

  @NonNull
  private static native double[] nativeGetLearnedDriveTimes();
  private static native void nativeResetLearnedDriveTimes();

  private static native int nativeGetOptions(int routerType);

  private static native int nativeGetSupportedOptions(int routerType);

  private static native void nativeAddOption(int routerType, int option);

  private static native void nativeRemoveOption(int routerType, int option);

  private static native boolean nativeIsRouteOptimizationEnabled();

  private static native void nativeSetRouteOptimizationEnabled(boolean enabled);

  private static native int nativeGetMaxSpeedKmh();

  private static native void nativeSetMaxSpeedKmh(int speedKmh);

  private static native int nativeGetCurvyMaxSpeedKmh();

  private static native void nativeSetCurvyMaxSpeedKmh(int speedKmh);

  private static native int nativeGetVehicleHeightCm();

  private static native void nativeSetVehicleHeightCm(int heightCm);

  @NonNull
  private static native String nativeGetVignetteCountries();

  @NonNull
  private static native String nativeGetVignettes();

  private static native void nativeSetVignettes(@NonNull String codes);
}
