package app.organicmaps.sdk.maplayer.thermal;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.util.LruCache;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import app.organicmaps.sdk.util.log.Logger;
import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.TimeUnit;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Maps&Fly F1: thermal forecast maps of soaringmeteo.org (WRF model of the Swiss soaring club CSM,
 * 2 km over the central, eastern and southern Alps, 6 km over the Alps and southern Germany).
 * Free for personal, non-commercial use (CC BY-NC 4.0), credit "soaringmeteo.org".
 *
 * Each forecast hour is one small PNG per zone in the WRF Lambert conformal projection. The tiles of
 * the map overlay are made from them on the phone, see {@link #getTile}.
 */
public final class SoaringMeteo implements LocalTiles.Source
{
  private static final String TAG = SoaringMeteo.class.getSimpleName();
  public static final String NAME = "soaringmeteo";
  private static final String BASE_URL = "https://soaringmeteo.org/v2/data/7/wrf/";
  private static final String FORECAST_JSON = "forecast.json";
  private static final String OVERVIEW = "alps-overview";
  // From zoom 8 the 2 km zones are worth their extra downloads.
  private static final int DETAIL_ZOOM = 8;
  public static final int MAX_ZOOM = 11;

  // "+proj=lcc +lat_1=46 +lat_2=46 +lat_0=46 +lon_0=10 +a=6370000 +b=6370000" (frontend map/Map.ts).
  private static final double R = 6370000.0;
  private static final double PHI0 = Math.toRadians(46.0);
  private static final double LAMBDA0 = Math.toRadians(10.0);
  private static final double N = Math.sin(PHI0);
  private static final double F = Math.cos(PHI0) * Math.pow(Math.tan(Math.PI / 4 + PHI0 / 2), N) / N;
  private static final double RHO0 = R * F / Math.pow(Math.tan(Math.PI / 4 + PHI0 / 2), N);

  /** A map of the forecast, with the colour classes of backend out/Raster.scala. */
  public static final class Variable
  {
    @NonNull
    public final String mPath;
    @NonNull
    public final int[] mColors;
    // Upper class bounds, mLimits[i] belongs to mColors[i]; the last colour is for everything above.
    @NonNull
    public final double[] mLimits;
    @NonNull
    public final String mUnit;

    Variable(@NonNull String path, @NonNull String unit, @NonNull double[] limits, @NonNull int[] colors)
    {
      mPath = path;
      mUnit = unit;
      mLimits = limits;
      mColors = colors;
    }
  }

  private static final int[] RAMP = {0xff333333, 0xff990099, 0xffff0000, 0xffff9900, 0xffffcc00,
                                     0xffffff00, 0xff66ff00, 0xff00ffff, 0xff99ffff, 0xffffffff};
  public static final Variable THERMAL_VELOCITY =
      new Variable("thermal-velocity", "m/s", new double[] {0.25, 0.5, 0.75, 1, 1.25, 1.5, 1.75, 2, 2.5, 3}, RAMP);
  public static final Variable SOARING_LAYER_DEPTH = new Variable(
      "soaring-layer-depth", "m", new double[] {250, 500, 750, 1000, 1250, 1500, 1750, 2000, 2250, 2500}, RAMP);
  public static final Variable XC_POTENTIAL =
      new Variable("xc-potential", "%", new double[] {10, 20, 30, 40, 50, 60, 70, 80, 90, 100}, RAMP);
  public static final Variable CUMULUS_DEPTH =
      new Variable("cumulus-depth", "m", new double[] {50, 400, 800, 1500, 3000},
                   new int[] {0x00ffffff, 0x7fffffff, 0xffffffff, 0xffffff00, 0xffff0000});
  // Cloud cover in %, rain from 0.2 mm/h as 100 + mm/h (backend: rain >= 0.2 mm shown as rain).
  public static final Variable CLOUDS_RAIN = new Variable(
      "clouds-rain", "%", new double[] {5, 20, 40, 60, 80, 100, 101, 102, 104, 106, 110, 120, 130, 150, 200},
      new int[] {0x00ffffff, 0xffffffff, 0xffbdbdbd, 0xff888888, 0xff4d4d4d, 0xff111111, 0xff9df8f6, 0xff0000ff,
                 0xff2a933b, 0xff49ff36, 0xfffcff2d, 0xfffaca1e, 0xfff87c00, 0xfff70c00, 0xffac00db});

  public static final class Zone
  {
    @NonNull
    final String mId;
    // minX, minY, maxX, maxY in the Lambert projection, metres.
    @NonNull
    final double[] mExtent;

    Zone(@NonNull String id, @NonNull double[] extent)
    {
      mId = id;
      mExtent = extent;
    }
  }

  /** One forecast run, covering a day from 06:00 UTC on. */
  public static final class Run
  {
    @NonNull
    public final String mPath;
    public final long mInitMs;
    public final long mFirstMs;
    // Hour offsets 0..mLatest.
    public final int mLatest;
    @NonNull
    final List<String> mZones;

    Run(@NonNull String path, long initMs, long firstMs, int latest, @NonNull List<String> zones)
    {
      mPath = path;
      mInitMs = initMs;
      mFirstMs = firstMs;
      mLatest = latest;
      mZones = zones;
    }
  }

  // Decoded images "run/zone/variable/hour" -> width, height, pixels; overview images are 264 x 192.
  private static final class Image
  {
    final int mWidth;
    final int mHeight;
    @NonNull
    final int[] mPixels;

    Image(int width, int height, @NonNull int[] pixels)
    {
      mWidth = width;
      mHeight = height;
      mPixels = pixels;
    }
  }

  @NonNull
  private final File mDir;
  private final Map<String, Zone> mZones = new HashMap<>();
  private final Map<String, Run> mRuns = new HashMap<>();
  private final LruCache<String, Image> mImages = new LruCache<>(48);
  // Images that could not be loaded, not retried for a minute (offline, zone missing in a run).
  private final Map<String, Long> mMissing = new HashMap<>();

  SoaringMeteo(@NonNull File dir)
  {
    mDir = new File(dir, NAME);
  }

  /**
   * Reads the list of forecast runs, from the server or offline from the last copy, and returns the
   * newest run for each forecast day, oldest day first. Blocking.
   */
  @NonNull
  List<Run> loadRuns()
  {
    final File file = new File(mDir, FORECAST_JSON);
    String json = null;
    try
    {
      json = Downloads.downloadString(BASE_URL + FORECAST_JSON);
      if (json != null)
        Downloads.writeString(file, json);
    }
    catch (Exception e)
    {
      Logger.w(TAG, "forecast.json not loaded, using the last copy", e);
    }
    if (json == null)
      json = Downloads.readString(file);
    if (json == null)
      return Collections.emptyList();
    try
    {
      return parseRuns(json);
    }
    catch (Exception e)
    {
      Logger.e(TAG, "Bad forecast.json", e);
      return Collections.emptyList();
    }
  }

  @NonNull
  private synchronized List<Run> parseRuns(@NonNull String json) throws Exception
  {
    final JSONObject root = new JSONObject(json);
    final JSONArray zones = root.getJSONArray("zones");
    for (int i = 0; i < zones.length(); ++i)
    {
      final JSONObject zone = zones.getJSONObject(i);
      final JSONArray e = zone.getJSONObject("raster").getJSONArray("extent");
      final String id = zone.getString("id");
      mZones.put(id, new Zone(id, new double[] {e.getDouble(0), e.getDouble(1), e.getDouble(2), e.getDouble(3)}));
    }

    // The newest run of each first day wins.
    final Map<Long, Run> byDay = new HashMap<>();
    final JSONArray forecasts = root.getJSONArray("forecasts");
    for (int i = 0; i < forecasts.length(); ++i)
    {
      final JSONObject f = forecasts.getJSONObject(i);
      final List<String> runZones = new ArrayList<>();
      final JSONArray z = f.getJSONArray("zones");
      for (int j = 0; j < z.length(); ++j)
        runZones.add(z.getString(j));
      final long init = Downloads.parseIsoUtc(f.getString("init"));
      final long first = f.has("first") ? Downloads.parseIsoUtc(f.getString("first")) : init;
      final Run run = new Run(f.getString("path"), init, first, f.getInt("latest"), runZones);
      mRuns.put(run.mPath, run);
      final long day = first / TimeUnit.DAYS.toMillis(1);
      final Run old = byDay.get(day);
      if (old == null || old.mInitMs < run.mInitMs)
        byDay.put(day, run);
    }
    final List<Run> result = new ArrayList<>(byDay.values());
    Collections.sort(result, (a, b) -> Long.compare(a.mFirstMs, b.mFirstMs));
    return result;
  }

  @NonNull
  static String[] tileKey(@NonNull Run run, @NonNull Variable variable, int hour)
  {
    return new String[] {run.mPath, variable.mPath, String.valueOf(hour)};
  }

  @Nullable
  @Override
  public byte[] getTile(@NonNull List<String> key, int z, int x, int y) throws Exception
  {
    if (key.size() != 3)
      return null;
    final Run run;
    synchronized (this)
    {
      run = mRuns.get(key.get(0));
    }
    if (run == null)
      return null;
    final String variable = key.get(1);
    final int hour = Integer.parseInt(key.get(2));

    // 2 km zones first, the 6 km overview fills the rest.
    final List<Zone> zones = new ArrayList<>();
    final List<Image> images = new ArrayList<>();
    final double west = LocalTiles.tileXToLon(x, z);
    final double east = LocalTiles.tileXToLon(x + 1, z);
    final double north = LocalTiles.tileYToLat(y, z);
    final double south = LocalTiles.tileYToLat(y + 1, z);
    for (String id : run.mZones)
    {
      if (OVERVIEW.equals(id) || z < DETAIL_ZOOM)
        continue;
      addZone(run, id, variable, hour, west, east, south, north, zones, images);
    }
    addZone(run, OVERVIEW, variable, hour, west, east, south, north, zones, images);
    if (zones.isEmpty())
      return null;

    final int size = LocalTiles.TILE_SIZE;
    final int[] out = new int[size * size];
    final double[] lons = new double[size];
    for (int i = 0; i < size; ++i)
      lons[i] = Math.toRadians(LocalTiles.tileXToLon(x + (i + 0.5) / size, z));
    boolean any = false;
    final double[] xy = new double[2];
    for (int row = 0; row < size; ++row)
    {
      final double lat = Math.toRadians(LocalTiles.tileYToLat(y + (row + 0.5) / size, z));
      final double rho = R * F / Math.pow(Math.tan(Math.PI / 4 + lat / 2), N);
      for (int col = 0; col < size; ++col)
      {
        final double theta = N * (lons[col] - LAMBDA0);
        xy[0] = rho * Math.sin(theta);
        xy[1] = RHO0 - rho * Math.cos(theta);
        for (int i = 0; i < zones.size(); ++i)
        {
          final int color = sample(zones.get(i), images.get(i), xy[0], xy[1]);
          if (color != 0)
          {
            out[row * size + col] = color;
            any = true;
            break;
          }
        }
      }
    }
    return any ? LocalTiles.encodePng(out) : null;
  }

  /** The class of |variable| at the given place, as an index into mColors, or -1 without data. */
  int classAt(@NonNull Run run, @NonNull Variable variable, int hour, double lat, double lon)
  {
    final double[] xy = project(lat, lon);
    final List<String> ids = new ArrayList<>(run.mZones);
    ids.remove(OVERVIEW);
    ids.add(OVERVIEW);
    for (String id : ids)
    {
      final Zone zone;
      synchronized (this)
      {
        zone = mZones.get(id);
      }
      if (zone == null || !inside(zone, xy[0], xy[1]))
        continue;
      final Image image = loadImage(run, id, variable.mPath, hour);
      if (image == null)
        continue;
      final int color = sample(zone, image, xy[0], xy[1]);
      if (color == 0)
        continue;
      int best = -1;
      int bestDistance = Integer.MAX_VALUE;
      for (int i = 0; i < variable.mColors.length; ++i)
      {
        final int d = colorDistance(color, variable.mColors[i]);
        if (d < bestDistance)
        {
          bestDistance = d;
          best = i;
        }
      }
      return best;
    }
    return -1;
  }

  /** Downloads every image of the run for the given variables, for offline use. Blocking. */
  int prefetch(@NonNull Run run, @NonNull List<Variable> variables, @NonNull Downloads.Progress progress)
  {
    final int total = run.mZones.size() * variables.size() * (run.mLatest + 1);
    int done = 0;
    int failed = 0;
    for (Variable variable : variables)
    {
      for (String zone : run.mZones)
      {
        for (int hour = 0; hour <= run.mLatest; ++hour)
        {
          if (progress.isCancelled())
            return failed;
          if (!ensureFile(run, zone, variable.mPath, hour))
            ++failed;
          progress.onProgress(++done, total);
        }
      }
    }
    return failed;
  }

  private void addZone(@NonNull Run run, @NonNull String id, @NonNull String variable, int hour, double west,
                       double east, double south, double north, @NonNull List<Zone> zones, @NonNull List<Image> images)
      throws IOException
  {
    final Zone zone;
    synchronized (this)
    {
      zone = mZones.get(id);
    }
    if (zone == null || !overlaps(zone, west, east, south, north))
      return;
    final Image image = loadImage(run, id, variable, hour);
    // An error, not an empty tile: the overlay would keep an empty tile in its cache.
    if (image == null)
      throw new IOException("No image " + id + " " + variable + " " + hour);
    zones.add(zone);
    images.add(image);
  }

  // The Lambert box of a tile is curved; its corners and edge midpoints are close enough for a check.
  private static boolean overlaps(@NonNull Zone zone, double west, double east, double south, double north)
  {
    double minX = Double.MAX_VALUE, minY = Double.MAX_VALUE, maxX = -Double.MAX_VALUE, maxY = -Double.MAX_VALUE;
    final double midLon = (west + east) / 2;
    final double midLat = (south + north) / 2;
    final double[][] points = {{south, west},   {south, east},   {north, west},  {north, east},
                               {south, midLon}, {north, midLon}, {midLat, west}, {midLat, east}};
    for (double[] p : points)
    {
      final double[] xy = project(p[0], p[1]);
      minX = Math.min(minX, xy[0]);
      maxX = Math.max(maxX, xy[0]);
      minY = Math.min(minY, xy[1]);
      maxY = Math.max(maxY, xy[1]);
    }
    final double[] e = zone.mExtent;
    return maxX >= e[0] && minX <= e[2] && maxY >= e[1] && minY <= e[3];
  }

  @NonNull
  static double[] project(double latDeg, double lonDeg)
  {
    final double lat = Math.toRadians(latDeg);
    final double rho = R * F / Math.pow(Math.tan(Math.PI / 4 + lat / 2), N);
    final double theta = N * (Math.toRadians(lonDeg) - LAMBDA0);
    return new double[] {rho * Math.sin(theta), RHO0 - rho * Math.cos(theta)};
  }

  private static boolean inside(@NonNull Zone zone, double x, double y)
  {
    final double[] e = zone.mExtent;
    return x >= e[0] && x < e[2] && y > e[1] && y <= e[3];
  }

  // Nearest pixel; rows run from north to south (backend Raster.makeTile).
  private static int sample(@NonNull Zone zone, @NonNull Image image, double x, double y)
  {
    if (!inside(zone, x, y))
      return 0;
    final double[] e = zone.mExtent;
    final int col = (int) ((x - e[0]) / (e[2] - e[0]) * image.mWidth);
    final int row = (int) ((e[3] - y) / (e[3] - e[1]) * image.mHeight);
    if (col < 0 || col >= image.mWidth || row < 0 || row >= image.mHeight)
      return 0;
    return image.mPixels[row * image.mWidth + col];
  }

  private static int colorDistance(int a, int b)
  {
    int d = 0;
    for (int shift = 0; shift <= 24; shift += 8)
    {
      final int c = ((a >>> shift) & 0xff) - ((b >>> shift) & 0xff);
      d += c * c;
    }
    return d;
  }

  @NonNull
  private File imageFile(@NonNull Run run, @NonNull String zone, @NonNull String variable, int hour)
  {
    return new File(mDir, run.mPath + "/" + zone + "/" + variable + "/" + hour + ".png");
  }

  @Nullable
  private Image loadImage(@NonNull Run run, @NonNull String zone, @NonNull String variable, int hour)
  {
    final String key = run.mPath + "/" + zone + "/" + variable + "/" + hour;
    final Image cached = mImages.get(key);
    if (cached != null)
      return cached;
    if (!ensureFile(run, zone, variable, hour))
      return null;
    final Bitmap bitmap = BitmapFactory.decodeFile(imageFile(run, zone, variable, hour).getPath());
    if (bitmap == null)
      return null;
    final int[] pixels = new int[bitmap.getWidth() * bitmap.getHeight()];
    bitmap.getPixels(pixels, 0, bitmap.getWidth(), 0, 0, bitmap.getWidth(), bitmap.getHeight());
    final Image image = new Image(bitmap.getWidth(), bitmap.getHeight(), pixels);
    bitmap.recycle();
    mImages.put(key, image);
    return image;
  }

  private boolean ensureFile(@NonNull Run run, @NonNull String zone, @NonNull String variable, int hour)
  {
    final File file = imageFile(run, zone, variable, hour);
    if (file.length() > 0)
      return true;
    // One download per file, tiles of the same hour wait for it.
    final String key = file.getPath().intern();
    synchronized (key)
    {
      return file.length() > 0 || download(run, zone, variable, hour, file, key);
    }
  }

  private boolean download(@NonNull Run run, @NonNull String zone, @NonNull String variable, int hour,
                           @NonNull File file, @NonNull String key)
  {
    synchronized (mMissing)
    {
      final Long failedAt = mMissing.get(key);
      if (failedAt != null && System.currentTimeMillis() - failedAt < TimeUnit.MINUTES.toMillis(1))
        return false;
    }
    final boolean ok = Downloads.downloadFile(BASE_URL + run.mPath + "/" + zone + "/" + variable + "/" + hour + ".png",
                                              file, Downloads.PNG_MAGIC);
    if (!ok)
    {
      synchronized (mMissing)
      {
        mMissing.put(key, System.currentTimeMillis());
      }
    }
    return ok;
  }

  /** Deletes the images of runs that are no longer offered. */
  void deleteOldRuns(@NonNull List<Run> current)
  {
    final File[] dirs = mDir.listFiles();
    if (dirs == null)
      return;
    final List<String> keep = new ArrayList<>();
    for (Run run : current)
      keep.add(run.mPath);
    for (File dir : dirs)
    {
      if (dir.isDirectory() && !keep.contains(dir.getName()))
        Downloads.deleteRecursively(dir);
    }
  }
}
