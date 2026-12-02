package app.organicmaps.maplayer;

import android.content.Context;
import androidx.annotation.NonNull;
import androidx.annotation.StringRes;
import app.organicmaps.R;
import app.organicmaps.sdk.maplayer.WatersportLayer;
import app.organicmaps.util.Utils;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import java.util.ArrayList;
import java.util.List;

/**
 * Maps&Fly: a tapped place of the Wassersport overlay: its type, name, label and OpenStreetMap tags, with a
 * route to it and a link to OpenStreetMap.
 */
public final class WatersportSheet
{
  private WatersportSheet() {}

  public static void show(@NonNull Context context, @NonNull WatersportLayer.Place place, @NonNull Runnable route)
  {
    final String type = context.getString(typeName(place.mType));
    final List<String> lines = new ArrayList<>();
    if (!place.mName.isEmpty())
      lines.add(type);
    if (!place.mLabel.isEmpty())
      lines.add(place.mLabel);
    if (!place.mInfo.isEmpty())
    {
      lines.add("");
      for (String tag : place.mInfo.split("\n"))
        lines.add(tag.replaceFirst("=", " = "));
    }
    lines.add("");
    lines.add(context.getString(R.string.watersport_osm_note));

    final MaterialAlertDialogBuilder builder =
        new MaterialAlertDialogBuilder(context)
            .setTitle(place.mName.isEmpty() ? type : place.mName)
            .setMessage(String.join("\n", lines))
            .setPositiveButton(R.string.p2p_to_here, (dialog, which) -> route.run())
            .setNegativeButton(R.string.close, null);
    final String url = place.getOsmUrl();
    if (!url.isEmpty())
      builder.setNeutralButton(R.string.flight_site_link_osm, (dialog, which) -> Utils.openUrl(context, url));
    builder.show();
  }

  @StringRes
  private static int typeName(int type)
  {
    return switch (type)
    {
      case WatersportLayer.ACCESS -> R.string.watersport_access;
      case WatersportLayer.REST -> R.string.watersport_rest;
      case WatersportLayer.SLIPWAY -> R.string.watersport_slipway;
      case WatersportLayer.RENTAL -> R.string.watersport_rental;
      case WatersportLayer.CLUB -> R.string.watersport_club;
      case WatersportLayer.LOCK -> R.string.watersport_lock;
      case WatersportLayer.WEIR -> R.string.watersport_weir;
      case WatersportLayer.DAM -> R.string.watersport_dam;
      case WatersportLayer.RAPIDS -> R.string.watersport_rapids;
      case WatersportLayer.PORTAGE -> R.string.watersport_portage;
      case WatersportLayer.CLOSED -> R.string.watersport_closed;
      case WatersportLayer.KM -> R.string.watersport_km;
      case WatersportLayer.CLEARANCE -> R.string.watersport_clearance;
      case WatersportLayer.BUOY_RED, WatersportLayer.BUOY_GREEN -> R.string.watersport_buoy_lateral;
      case WatersportLayer.BUOY_CARDINAL -> R.string.watersport_buoy_cardinal;
      case WatersportLayer.BUOY_DANGER -> R.string.watersport_buoy_danger;
      case WatersportLayer.BUOY_SAFE -> R.string.watersport_buoy_safe;
      case WatersportLayer.NOTICE -> R.string.watersport_notice;
      case WatersportLayer.LIGHT -> R.string.watersport_light;
      default -> R.string.watersport_buoy_special;
    };
  }
}
