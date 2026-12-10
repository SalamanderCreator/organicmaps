package app.organicmaps.sdk.maplayer;

import androidx.annotation.MainThread;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import java.util.function.Consumer;

/**
 * Maps&Fly: the "Wassersport" overlay for canoe tours, on top of any map mode: access points, rest places,
 * locks, weirs, closures, portages, whitewater, river kilometers, clearances, buoys and fairways. See
 * libs/map/watersport_layer.hpp.
 */
public final class WatersportLayer
{
  /** Place types, the numbers of WatersportLayer::PointType in the core. */
  public static final int ACCESS = 0;
  public static final int REST = 1;
  public static final int SLIPWAY = 2;
  public static final int RENTAL = 3;
  public static final int CLUB = 4;
  public static final int LOCK = 5;
  public static final int WEIR = 6;
  public static final int DAM = 7;
  public static final int RAPIDS = 8;
  public static final int PORTAGE = 9;
  public static final int CLOSED = 10;
  public static final int KM = 11;
  public static final int CLEARANCE = 12;
  public static final int BUOY_RED = 13;
  public static final int BUOY_GREEN = 14;
  public static final int BUOY_YELLOW = 15;
  public static final int BUOY_CARDINAL = 16;
  public static final int BUOY_DANGER = 17;
  public static final int BUOY_SAFE = 18;
  public static final int NOTICE = 19;
  public static final int LIGHT = 20;

  /** A tapped place of the overlay. */
  public static final class Place
  {
    public final int mType;
    @NonNull
    public final String mName;
    /** E.g. "km 12", "3.2 m" or "III". */
    @NonNull
    public final String mLabel;
    /** OpenStreetMap tags as "key=value" lines. */
    @NonNull
    public final String mInfo;
    /** "n123", "w123" or "r123". */
    @NonNull
    public final String mOsmId;
    public final double mLat;
    public final double mLon;

    Place(int type, @NonNull String name, @NonNull String label, @NonNull String info, @NonNull String osmId,
          double lat, double lon)
    {
      mType = type;
      mName = name;
      mLabel = label;
      mInfo = info;
      mOsmId = osmId;
      mLat = lat;
      mLon = lon;
    }

    @NonNull
    public String getOsmUrl()
    {
      if (mOsmId.length() < 2)
        return "";
      final String kind = switch (mOsmId.charAt(0))
      {
        case 'w' -> "way";
        case 'r' -> "relation";
        default -> "node";
      };
      return "https://www.openstreetmap.org/" + kind + "/" + mOsmId.substring(1);
    }
  }

  private static boolean sListening;
  @Nullable
  private static Consumer<Place> sTapListener;

  private WatersportLayer() {}

  public static boolean isEnabled()
  {
    return nativeIsEnabled();
  }

  public static void setEnabled(boolean enabled)
  {
    nativeSetEnabled(enabled);
  }

  /** Hides the overlay without changing its setting, e.g. during the car navigation. */
  public static void setHidden(boolean hidden)
  {
    nativeSetHidden(hidden);
  }

  /** Called instead of the place page for a tapped place of the overlay. */
  @MainThread
  public static void setTapListener(@Nullable Consumer<Place> listener)
  {
    if (!sListening)
    {
      sListening = true;
      nativeSetListener(new NativeListener());
    }
    sTapListener = listener;
  }

  private static final class NativeListener
  {
    // Called by the core on the UI thread.
    @SuppressWarnings("unused")
    public void onPlaceTapped(int type, @NonNull String name, @NonNull String label, @NonNull String info,
                              @NonNull String osmId, double lat, double lon)
    {
      if (sTapListener != null)
        sTapListener.accept(new Place(type, name, label, info, osmId, lat, lon));
    }
  }

  private static native void nativeSetEnabled(boolean enabled);
  private static native boolean nativeIsEnabled();
  private static native void nativeSetHidden(boolean hidden);
  private static native void nativeSetListener(@NonNull Object listener);
}
