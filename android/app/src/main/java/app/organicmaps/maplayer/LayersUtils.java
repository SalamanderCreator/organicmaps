package app.organicmaps.maplayer;

import app.organicmaps.sdk.Framework;
import app.organicmaps.sdk.maplayer.Mode;
import java.util.ArrayList;
import java.util.List;

public class LayersUtils
{
  // Maps&Fly: layers that switch the whole map style, shown as the first group.
  public static List<Mode> getAvailableModes()
  {
    return List.of(Mode.OUTDOORS, Mode.TREKKING, Mode.CAMPER, Mode.FLIGHT);
  }

  // Maps&Fly: layers drawn on top of the map style, shown as the second group.
  public static List<Mode> getAvailableOverlays()
  {
    List<Mode> overlays = new ArrayList<>();
    overlays.add(Mode.ISOLINES);
    overlays.add(Mode.HIKING);
    overlays.add(Mode.CYCLING);
    overlays.add(Mode.WATERSPORT);
    overlays.add(Mode.DISTANCE);
    overlays.add(Mode.RAIN_RADAR);
    overlays.add(Mode.THERMAL);
    // Maps&Fly hides the subway layer; traffic is not offered upstream either.
    // The Satellite toggle is a quick on/off for an already-configured source; configuration lives in
    // Settings, so only offer the button once a server URL is set.
    if (!Framework.nativeGetBackgroundTilesUrl().isEmpty())
      overlays.add(Mode.SATELLITE);
    return overlays;
  }
}
