package app.organicmaps.sdk.maplayer.thermal;

import android.database.Cursor;
import android.database.sqlite.SQLiteDatabase;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import app.organicmaps.sdk.util.log.Logger;
import java.io.File;
import java.io.IOException;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.TimeZone;

/**
 * Maps&Fly F2: vertical air movement ("ascendance") of EDL Soaring, one MBTiles file per hour and
 * pressure level, the way XCSoar loads it (src/Weather/EDL). The service publishes no terms of use,
 * so it is for private use only and each file is downloaded once and kept for the day.
 */
public final class Edl implements LocalTiles.Source
{
  private static final String TAG = Edl.class.getSimpleName();
  public static final String NAME = "edl";
  private static final String BASE_URL = "https://www.edl-soaring.com/mbtiles/extract_mbtiles_from_date.php";
  // Pressure levels in hPa and their usual height, for the labels.
  public static final int[] LEVELS_HPA = {900, 800, 700, 600, 500};
  public static final int[] LEVELS_HEIGHT_M = {1000, 2000, 3000, 4200, 5600};

  /** Zoom range and coverage of a downloaded file. */
  public static final class Info
  {
    public final int mMinZoom;
    public final int mMaxZoom;
    // west, south, east, north, or null when the file does not say.
    @Nullable
    public final double[] mBounds;

    Info(int minZoom, int maxZoom, @Nullable double[] bounds)
    {
      mMinZoom = minZoom;
      mMaxZoom = maxZoom;
      mBounds = bounds;
    }
  }

  @NonNull
  private final File mDir;
  private final Map<String, SQLiteDatabase> mOpen = new HashMap<>();
  private final Map<String, Info> mInfos = new HashMap<>();

  Edl(@NonNull File dir)
  {
    mDir = new File(dir, NAME);
  }

  /** "20261210_120000_80000.mbtiles", the XCSoar cache name of the hour |utcMs| and level |hPa|. */
  @NonNull
  static String fileName(long utcMs, int hPa)
  {
    final SimpleDateFormat format = new SimpleDateFormat("yyyyMMdd_HH0000", Locale.US);
    format.setTimeZone(TimeZone.getTimeZone("UTC"));
    return format.format(new Date(utcMs)) + "_" + (hPa * 100) + ".mbtiles";
  }

  @NonNull
  private static String url(long utcMs, int hPa)
  {
    final SimpleDateFormat format = new SimpleDateFormat("yyyy-MM-dd'+'HH':00:00'", Locale.US);
    format.setTimeZone(TimeZone.getTimeZone("UTC"));
    return BASE_URL + "?fdate=" + format.format(new Date(utcMs)) + "&isobare=" + (hPa * 100);
  }

  boolean isDownloaded(long utcMs, int hPa)
  {
    return new File(mDir, fileName(utcMs, hPa)).length() > 0;
  }

  /** Downloads the file of one hour and level if it is not there yet. Blocking. */
  boolean ensure(long utcMs, int hPa)
  {
    final File file = new File(mDir, fileName(utcMs, hPa));
    if (file.length() > 0)
      return true;
    // One download per file: the panel and the day download may ask for the same hour.
    synchronized (file.getPath().intern())
    {
      return file.length() > 0 || download(utcMs, hPa, file);
    }
  }

  private boolean download(long utcMs, int hPa, @NonNull File file)
  {
    final boolean ok = Downloads.downloadFile(url(utcMs, hPa), file, Downloads.SQLITE_MAGIC);
    Logger.i(TAG, "EDL " + file.getName() + (ok ? " loaded, " + file.length() + " bytes" : " not available"));
    return ok;
  }

  @Nullable
  synchronized Info getInfo(@NonNull String fileName)
  {
    Info info = mInfos.get(fileName);
    if (info != null)
      return info;
    final SQLiteDatabase db = open(fileName);
    if (db == null)
      return null;
    final Map<String, String> meta = new HashMap<>();
    try (Cursor c = db.rawQuery("SELECT name, value FROM metadata", null))
    {
      while (c.moveToNext())
        meta.put(c.getString(0), c.getString(1));
    }
    catch (Exception e)
    {
      Logger.w(TAG, "No metadata in " + fileName, e);
    }
    int minZoom = parseInt(meta.get("minzoom"), -1);
    int maxZoom = parseInt(meta.get("maxzoom"), -1);
    if (minZoom < 0 || maxZoom < 0)
    {
      try (Cursor c = db.rawQuery("SELECT MIN(zoom_level), MAX(zoom_level) FROM tiles", null))
      {
        if (c.moveToFirst())
        {
          minZoom = c.getInt(0);
          maxZoom = c.getInt(1);
        }
      }
    }
    double[] bounds = null;
    final String b = meta.get("bounds");
    if (b != null)
    {
      final String[] parts = b.split(",");
      if (parts.length == 4)
      {
        bounds = new double[4];
        for (int i = 0; i < 4; ++i)
          bounds[i] = Double.parseDouble(parts[i].trim());
      }
    }
    info = new Info(Math.max(0, minZoom), Math.max(0, maxZoom), bounds);
    mInfos.put(fileName, info);
    return info;
  }

  @Nullable
  @Override
  public byte[] getTile(@NonNull List<String> key, int z, int x, int y) throws IOException
  {
    if (key.size() != 1)
      return null;
    final String fileName = key.get(0);
    final Info info = getInfo(fileName);
    // An error, not an empty tile: the overlay would keep an empty tile in its cache.
    if (info == null)
      throw new IOException("No EDL file " + fileName);
    if (z < info.mMinZoom || z > info.mMaxZoom)
      return null;
    return readTile(fileName, z, x, y);
  }

  @Nullable
  private synchronized byte[] readTile(@NonNull String fileName, int z, int x, int y)
  {
    final SQLiteDatabase db = open(fileName);
    if (db == null)
      return null;
    // MBTiles rows count from the south (TMS).
    final int row = (1 << z) - 1 - y;
    try (Cursor c = db.rawQuery("SELECT tile_data FROM tiles WHERE zoom_level=? AND tile_column=? AND tile_row=?",
                                new String[] {String.valueOf(z), String.valueOf(x), String.valueOf(row)}))
    {
      return c.moveToFirst() ? c.getBlob(0) : null;
    }
  }

  /** Vertical speed in m/s at the place, or NaN without data. */
  double valueAt(@NonNull String fileName, double lat, double lon)
  {
    final Info info = getInfo(fileName);
    if (info == null)
      return Double.NaN;
    final int z = info.mMaxZoom;
    final double tx = (lon + 180.0) / 360.0 * (1 << z);
    final double latRad = Math.toRadians(lat);
    final double ty = (1 - Math.log(Math.tan(latRad) + 1 / Math.cos(latRad)) / Math.PI) / 2 * (1 << z);
    final byte[] png = readTile(fileName, z, (int) tx, (int) ty);
    if (png == null)
      return Double.NaN;
    final Bitmap bitmap = BitmapFactory.decodeByteArray(png, 0, png.length);
    if (bitmap == null)
      return Double.NaN;
    final int px = Math.min(bitmap.getWidth() - 1, (int) ((tx - Math.floor(tx)) * bitmap.getWidth()));
    final int py = Math.min(bitmap.getHeight() - 1, (int) ((ty - Math.floor(ty)) * bitmap.getHeight()));
    final int color = bitmap.getPixel(px, py);
    bitmap.recycle();
    return decodeAscendancy(color);
  }

  /** One colour of the EDL scale, from the tiles of a downloaded file. */
  public static final class LegendEntry
  {
    public final double mValue;
    public final int mColor;

    LegendEntry(double value, int color)
    {
      mValue = value;
      mColor = color;
    }
  }

  // Legend classes in m/s, the tiles' colours are sorted into them.
  private static final double LEGEND_STEP = 0.5;

  /**
   * The colours the file really uses, one per 0.5 m/s class from sink to climb: EDL publishes no scale,
   * so it is read from the tiles of the lowest zoom.
   */
  @NonNull
  synchronized List<LegendEntry> legend(@NonNull String fileName)
  {
    final List<LegendEntry> result = new java.util.ArrayList<>();
    final Info info = getInfo(fileName);
    final SQLiteDatabase db = open(fileName);
    if (info == null || db == null)
      return result;
    // Per class: colour -> count.
    final java.util.TreeMap<Integer, Map<Integer, Integer>> classes = new java.util.TreeMap<>();
    try (Cursor c = db.rawQuery("SELECT tile_data FROM tiles WHERE zoom_level=? LIMIT 16",
                                new String[] {String.valueOf(info.mMinZoom)}))
    {
      while (c.moveToNext())
      {
        final byte[] png = c.getBlob(0);
        final Bitmap bitmap = BitmapFactory.decodeByteArray(png, 0, png.length);
        if (bitmap == null)
          continue;
        final int w = bitmap.getWidth();
        final int h = bitmap.getHeight();
        final int[] pixels = new int[w * h];
        bitmap.getPixels(pixels, 0, w, 0, 0, w, h);
        bitmap.recycle();
        for (int i = 0; i < pixels.length; i += 3)
        {
          final double value = decodeAscendancy(pixels[i]);
          if (Double.isNaN(value))
            continue;
          final int cls = (int) Math.round(value / LEGEND_STEP);
          final Map<Integer, Integer> colors = classes.computeIfAbsent(cls, k -> new HashMap<>());
          colors.merge(pixels[i], 1, Integer::sum);
        }
      }
    }
    for (Map.Entry<Integer, Map<Integer, Integer>> entry : classes.entrySet())
    {
      int best = 0;
      int bestCount = -1;
      for (Map.Entry<Integer, Integer> color : entry.getValue().entrySet())
      {
        if (color.getValue() > bestCount)
        {
          bestCount = color.getValue();
          best = color.getKey();
        }
      }
      result.add(new LegendEntry(entry.getKey() * LEGEND_STEP, best));
    }
    return result;
  }

  /** XCSoar EDL::DecodeAscendancyPixel: the colours of the EDL palette as m/s, NaN when transparent. */
  static double decodeAscendancy(int argb)
  {
    final int a = (argb >>> 24) & 0xff;
    final int r = (argb >> 16) & 0xff;
    final int g = (argb >> 8) & 0xff;
    final int b = argb & 0xff;
    if (a == 0)
      return Double.NaN;
    if (r == 0 && g == 0 && b == 0)
      return a / 25.5 - 5.0;
    // Full-saturation palette colours encode the magnitude in alpha.
    if (r == 255 && g == 255 && b == 0)
      return 5.0 - a / 25.5;
    if (r == 0 && g == 255 && b == 255)
      return a / 25.5 - 5.0;
    // Pale yellow/cyan ramps and other hues use the RGB intensity.
    final int grb = g - r - b;
    final int rb = r - b;
    return (Math.abs(grb) >= Math.abs(rb) ? grb : rb) / 51.0;
  }

  @Nullable
  private SQLiteDatabase open(@NonNull String fileName)
  {
    SQLiteDatabase db = mOpen.get(fileName);
    if (db != null)
      return db;
    final File file = new File(mDir, fileName);
    if (file.length() == 0)
      return null;
    try
    {
      db = SQLiteDatabase.openDatabase(file.getPath(), null,
                                       SQLiteDatabase.OPEN_READONLY | SQLiteDatabase.NO_LOCALIZED_COLLATORS);
    }
    catch (Exception e)
    {
      Logger.e(TAG, "Cannot open " + fileName + ", deleting it", e);
      if (!file.delete())
        Logger.w(TAG, "Cannot delete " + file);
      return null;
    }
    // A handful of hours stays open, older ones are closed.
    if (mOpen.size() >= 8)
    {
      for (SQLiteDatabase old : mOpen.values())
        old.close();
      mOpen.clear();
    }
    mOpen.put(fileName, db);
    return db;
  }

  /** Deletes the files of other days than |keepUtcDays| (days since 1970, UTC). */
  synchronized void deleteOtherDays(@NonNull List<Long> keepUtcDays)
  {
    final File[] files = mDir.listFiles();
    if (files == null)
      return;
    final SimpleDateFormat format = new SimpleDateFormat("yyyyMMdd", Locale.US);
    format.setTimeZone(TimeZone.getTimeZone("UTC"));
    for (File file : files)
    {
      final String name = file.getName();
      if (name.length() < 8)
        continue;
      try
      {
        final Date date = format.parse(name.substring(0, 8));
        if (date != null && keepUtcDays.contains(date.getTime() / 86400000L))
          continue;
      }
      catch (Exception ignored)
      {
        // Not ours, delete too.
      }
      final SQLiteDatabase db = mOpen.remove(name);
      if (db != null)
        db.close();
      mInfos.remove(name);
      if (!file.delete())
        Logger.w(TAG, "Cannot delete " + file);
    }
  }

  private static int parseInt(@Nullable String text, int fallback)
  {
    try
    {
      return text == null ? fallback : Integer.parseInt(text.trim());
    }
    catch (NumberFormatException e)
    {
      return fallback;
    }
  }
}
