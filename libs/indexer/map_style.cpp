#include "indexer/map_style.hpp"

#include "base/assert.hpp"

MapStyle const kDefaultMapStyle = MapStyleDefaultLight;

MapStyle MapStyleFromSettings(std::string const & str)
{
  // MapStyleMerged is service style. It's unavailable for users.
  if (str == "MapStyleDefaultLight")
    return MapStyleDefaultLight;
  else if (str == "MapStyleDefaultDark")
    return MapStyleDefaultDark;
  else if (str == "MapStyleVehicleLight")
    return MapStyleVehicleLight;
  else if (str == "MapStyleVehicleDark")
    return MapStyleVehicleDark;
  else if (str == "MapStyleOutdoorsLight")
    return MapStyleOutdoorsLight;
  else if (str == "MapStyleOutdoorsDark")
    return MapStyleOutdoorsDark;
  else if (str == "MapStyleFlightLight")
    return MapStyleFlightLight;
  else if (str == "MapStyleFlightDark")
    return MapStyleFlightDark;
  else if (str == "MapStyleTrekkingLight")
    return MapStyleTrekkingLight;
  else if (str == "MapStyleTrekkingDark")
    return MapStyleTrekkingDark;
  else if (str == "MapStyleCamperLight")
    return MapStyleCamperLight;
  else if (str == "MapStyleCamperDark")
    return MapStyleCamperDark;

  return kDefaultMapStyle;
}

std::string MapStyleToString(MapStyle mapStyle)
{
  switch (mapStyle)
  {
  case MapStyleDefaultDark: return "MapStyleDefaultDark";
  case MapStyleDefaultLight: return "MapStyleDefaultLight";
  case MapStyleMerged: return "MapStyleMerged";
  case MapStyleVehicleDark: return "MapStyleVehicleDark";
  case MapStyleVehicleLight: return "MapStyleVehicleLight";
  case MapStyleOutdoorsDark: return "MapStyleOutdoorsDark";
  case MapStyleOutdoorsLight: return "MapStyleOutdoorsLight";
  case MapStyleFlightDark: return "MapStyleFlightDark";
  case MapStyleFlightLight: return "MapStyleFlightLight";
  case MapStyleTrekkingDark: return "MapStyleTrekkingDark";
  case MapStyleTrekkingLight: return "MapStyleTrekkingLight";
  case MapStyleCamperDark: return "MapStyleCamperDark";
  case MapStyleCamperLight: return "MapStyleCamperLight";

  case MapStyleCount: break;
  }
  ASSERT(false, ());
  return std::string();
}

std::string DebugPrint(MapStyle mapStyle)
{
  return MapStyleToString(mapStyle);
}

bool MapStyleIsDark(MapStyle mapStyle)
{
  for (auto const darkStyle : {MapStyleDefaultDark, MapStyleVehicleDark, MapStyleOutdoorsDark, MapStyleFlightDark,
                               MapStyleTrekkingDark, MapStyleCamperDark})
    if (mapStyle == darkStyle)
      return true;
  return false;
}

bool MapStyleIsVehicle(MapStyle mapStyle)
{
  return mapStyle == MapStyleVehicleLight || mapStyle == MapStyleVehicleDark;
}

MapStyle GetDarkMapStyleVariant(MapStyle mapStyle)
{
  if (MapStyleIsDark(mapStyle) || mapStyle == MapStyleMerged)
    return mapStyle;

  switch (mapStyle)
  {
  case MapStyleDefaultLight: return MapStyleDefaultDark;
  case MapStyleVehicleLight: return MapStyleVehicleDark;
  case MapStyleOutdoorsLight: return MapStyleOutdoorsDark;
  case MapStyleFlightLight: return MapStyleFlightDark;
  case MapStyleTrekkingLight: return MapStyleTrekkingDark;
  case MapStyleCamperLight: return MapStyleCamperDark;
  default: CHECK(false, ()); return MapStyleDefaultDark;
  }
}

MapStyle GetLightMapStyleVariant(MapStyle mapStyle)
{
  if (!MapStyleIsDark(mapStyle))
    return mapStyle;

  switch (mapStyle)
  {
  case MapStyleDefaultDark: return MapStyleDefaultLight;
  case MapStyleVehicleDark: return MapStyleVehicleLight;
  case MapStyleOutdoorsDark: return MapStyleOutdoorsLight;
  case MapStyleFlightDark: return MapStyleFlightLight;
  case MapStyleTrekkingDark: return MapStyleTrekkingLight;
  case MapStyleCamperDark: return MapStyleCamperLight;
  default: CHECK(false, ()); return MapStyleDefaultLight;
  }
}
