package app.organicmaps.sdk.maplayer;

import android.content.Context;
import android.content.SharedPreferences;
import androidx.annotation.NonNull;

/**
 * Maps&Fly: the "Mehrtagestour" layer switches the map to the trekking style, the outdoors style with
 * bigger, colored icons for water, stations, food shops, churches, cemeteries, ruins, caves and castles.
 * The app picks the map style from this flag, see ThemeSwitcher. It can't be on together with CamperLayer.
 */
public final class TrekkingLayer
{
  private static final String PREF_ENABLED = "TrekkingLayerEnabled";

  private TrekkingLayer() {}

  public static boolean isEnabled(@NonNull Context context)
  {
    return prefs(context).getBoolean(PREF_ENABLED, false);
  }

  public static void setEnabled(@NonNull Context context, boolean enabled)
  {
    prefs(context).edit().putBoolean(PREF_ENABLED, enabled).apply();
    if (enabled)
      CamperLayer.setEnabled(context, false);
  }

  @NonNull
  private static SharedPreferences prefs(@NonNull Context context)
  {
    return context.getSharedPreferences(context.getPackageName() + "_preferences", Context.MODE_PRIVATE);
  }
}
