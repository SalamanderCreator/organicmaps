package app.organicmaps.sdk.maplayer.thermal;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.util.TimeZone;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;

@RunWith(RobolectricTestRunner.class)
public class ThermalSourcesTest
{
  @Test
  public void lambertProjection()
  {
    // Origin of the soaringmeteo WRF grid.
    final double[] origin = SoaringMeteo.project(46, 10);
    assertEquals(0, origin[0], 1e-6);
    assertEquals(0, origin[1], 1e-6);
    // Markbachjoch lies in the "eastern-alps" zone (x 90..498 km, y -42..252 km).
    final double[] site = SoaringMeteo.project(47.43, 11.94);
    assertEquals(145940, site[0], 50);
    assertEquals(160778, site[1], 50);
  }

  @Test
  public void edlFileNames() throws Exception
  {
    final long utcMs = Downloads.parseIsoUtc("2026-12-11T12:00:00Z");
    assertEquals("20261211_120000_80000.mbtiles", Edl.fileName(utcMs, 800));
    assertEquals(utcMs, Downloads.parseIsoUtc("2026-12-11T12:00Z"));
    assertEquals("UTC", TimeZone.getTimeZone("UTC").getID());
  }

  @Test
  public void edlPixels()
  {
    assertTrue(Double.isNaN(Edl.decodeAscendancy(0x00ffffff)));
    // Full cyan encodes the climb in alpha, full yellow the sink.
    assertEquals(5.0, Edl.decodeAscendancy(0xff00ffff), 1e-9);
    assertEquals(-5.0, Edl.decodeAscendancy(0xffffff00), 1e-9);
    assertEquals(5.0, Edl.decodeAscendancy(0xff00ff00), 1e-9);
  }

  @Test
  public void classLabels()
  {
    assertEquals("≤ 0.25 m/s", ThermalForecast.classLabel(SoaringMeteo.THERMAL_VELOCITY, 0));
    assertEquals("1.25–1.5 m/s", ThermalForecast.classLabel(SoaringMeteo.THERMAL_VELOCITY, 5));
    assertEquals("> 2.5 m/s", ThermalForecast.classLabel(SoaringMeteo.THERMAL_VELOCITY, 9));
    assertEquals("80–100 %", ThermalForecast.classLabel(SoaringMeteo.CLOUDS_RAIN, 5));
    assertEquals("≤ 1 mm/h", ThermalForecast.classLabel(SoaringMeteo.CLOUDS_RAIN, 6));
    assertEquals("1–2 mm/h", ThermalForecast.classLabel(SoaringMeteo.CLOUDS_RAIN, 7));
  }
}
