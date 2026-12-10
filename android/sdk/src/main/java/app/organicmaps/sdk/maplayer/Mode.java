package app.organicmaps.sdk.maplayer;

import android.content.Context;
import android.widget.Toast;
import androidx.annotation.NonNull;
import app.organicmaps.sdk.Framework;
import app.organicmaps.sdk.R;
import app.organicmaps.sdk.maplayer.flight.FlightLayer;
import app.organicmaps.sdk.maplayer.isolines.IsolinesManager;
import app.organicmaps.sdk.maplayer.radar.RainRadar;
import app.organicmaps.sdk.maplayer.subway.SubwayManager;
import app.organicmaps.sdk.maplayer.thermal.ThermalForecast;
import app.organicmaps.sdk.maplayer.traffic.TrafficManager;

public enum Mode
{
  TRAFFIC {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return !SubwayManager.isEnabled() && TrafficManager.INSTANCE.isEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      TrafficManager.INSTANCE.setEnabled(isEnabled);
    }
  },

  SUBWAY {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return SubwayManager.isEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      SubwayManager.setEnabled(isEnabled);
    }
  },

  ISOLINES {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return IsolinesManager.isEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      IsolinesManager.setEnabled(isEnabled);
    }
  },

  OUTDOORS {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return Framework.nativeIsOutdoorsLayerEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      Framework.nativeSetOutdoorsLayerEnabled(isEnabled);
      // TODO: ThemeSwitcher is outside sdk package. Properly fix dependencies
      // ThemeSwitcher.INSTANCE.restart(true);
    }
  },

  HIKING {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return Framework.nativeIsHikingLayerEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      Framework.nativeSetHikingLayerEnabled(isEnabled);
      if (isEnabled)
        showUpdateToastIfNeeded(context);
    }
  },

  CYCLING {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return Framework.nativeIsCyclingLayerEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      Framework.nativeSetCyclingLayerEnabled(isEnabled);
      if (isEnabled)
        showUpdateToastIfNeeded(context);
    }
  },

  // Maps&Fly: 500 m, 1 km and 2 km circles and/or a dashed line with the straight-line distance, around
  // the own position and the selected place. A long press in the layers menu chooses the parts.
  DISTANCE {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return DistanceLayer.isEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      DistanceLayer.setEnabled(context, isEnabled);
    }
  },

  // Maps&Fly: multi-day hikes, bigger colored icons for water, stations, food and sights, see TrekkingLayer.
  TREKKING {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return TrekkingLayer.isEnabled(context);
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      TrekkingLayer.setEnabled(context, isEnabled);
    }
  },

  // Maps&Fly: travelling by camper van, colored icons for camper sites, parking, water and more, see CamperLayer.
  CAMPER {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return CamperLayer.isEnabled(context);
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      CamperLayer.setEnabled(context, isEnabled);
    }
  },

  // Maps&Fly: paragliding takeoffs and landings with their weather and obstacles around them, see FlightLayer.
  FLIGHT {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return FlightLayer.isEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      FlightLayer.setEnabled(context, isEnabled);
    }
  },

  // Maps&Fly: canoe tours, on top of any map mode, see WatersportLayer.
  WATERSPORT {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return WatersportLayer.isEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      WatersportLayer.setEnabled(isEnabled);
    }
  },

  SATELLITE {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return Framework.nativeIsBackgroundTilesEnabled();
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      // Keep the configured URL / cache size / area opacity; only flip the on/off flag.
      // Maps&Fly: without a configured URL the first ready-made source is used.
      if (isEnabled && Framework.nativeGetBackgroundTilesUrl().isEmpty())
        SatelliteSource.ESRI.apply(true);
      else
        Framework.nativeSetBackgroundTilesEnabled(isEnabled);
    }
  },

  // Maps&Fly: rain radar over the map, see RainRadar.
  RAIN_RADAR {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return RainRadar.isEnabled(context);
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      RainRadar.setEnabled(context, isEnabled);
    }
  },

  // Maps&Fly: thermal forecast maps (soaringmeteo.org, EDL), see ThermalForecast.
  THERMAL {
    @Override
    public boolean isEnabled(@NonNull Context context)
    {
      return ThermalForecast.isEnabled(context);
    }

    @Override
    public void setEnabled(@NonNull Context context, boolean isEnabled)
    {
      ThermalForecast.setEnabled(context, isEnabled);
    }
  };

  public abstract boolean isEnabled(@NonNull Context context);

  public abstract void setEnabled(@NonNull Context context, boolean isEnabled);

  public void showUpdateToastIfNeeded(@NonNull Context context)
  {
    if (Framework.nativeNeedUpdateForRoutes())
      Toast.makeText(context, R.string.routes_update_maps_text, Toast.LENGTH_SHORT).show();
  }
}
