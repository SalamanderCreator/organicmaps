package app.organicmaps.sdk.maplayer;

import android.content.Context;
import android.content.SharedPreferences;
import androidx.annotation.NonNull;

/**
 * Maps&Fly: the "Wohnmobil" layer switches the map to the camper style, the vehicle style with colored
 * icons for camper and camp sites, parking, toilets, fuel, dump stations, water taps and food shops, also
 * during the car navigation. The app picks the map style from this flag, see ThemeSwitcher. It can't be on
 * together with TrekkingLayer.
 */
public final class CamperLayer
{
  private static final String PREF_ENABLED = "CamperLayerEnabled";

  private CamperLayer() {}

  public static boolean isEnabled(@NonNull Context context)
  {
    return prefs(context).getBoolean(PREF_ENABLED, false);
  }

  public static void setEnabled(@NonNull Context context, boolean enabled)
  {
    prefs(context).edit().putBoolean(PREF_ENABLED, enabled).apply();
    if (enabled)
      TrekkingLayer.setEnabled(context, false);
  }

  @NonNull
  private static SharedPreferences prefs(@NonNull Context context)
  {
    return context.getSharedPreferences(context.getPackageName() + "_preferences", Context.MODE_PRIVATE);
  }
}
