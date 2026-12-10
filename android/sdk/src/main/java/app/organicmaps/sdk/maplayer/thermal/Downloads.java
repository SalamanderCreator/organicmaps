package app.organicmaps.sdk.maplayer.thermal;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import app.organicmaps.sdk.util.log.Logger;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.text.ParseException;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Locale;
import java.util.TimeZone;

/** Maps&Fly: small blocking HTTP and file helpers of the thermal forecast. */
final class Downloads
{
  private static final String TAG = Downloads.class.getSimpleName();
  static final byte[] PNG_MAGIC = {(byte) 0x89, 'P', 'N', 'G'};
  static final byte[] SQLITE_MAGIC = "SQLite format 3".getBytes(StandardCharsets.US_ASCII);

  interface Progress
  {
    void onProgress(int done, int total);

    boolean isCancelled();
  }

  private Downloads() {}

  @Nullable
  static String downloadString(@NonNull String url) throws Exception
  {
    final HttpURLConnection connection = open(url);
    try
    {
      if (connection.getResponseCode() != HttpURLConnection.HTTP_OK)
      {
        Logger.w(TAG, "HTTP " + connection.getResponseCode() + " for " + url);
        return null;
      }
      try (InputStream in = connection.getInputStream())
      {
        return new String(readAll(in), StandardCharsets.UTF_8);
      }
    }
    finally
    {
      connection.disconnect();
    }
  }

  /** Downloads to a temporary file and renames it once complete and starting with |magic|. */
  static boolean downloadFile(@NonNull String url, @NonNull File file, @NonNull byte[] magic)
  {
    final File tmp = new File(file.getPath() + ".part");
    HttpURLConnection connection = null;
    try
    {
      final File parent = file.getParentFile();
      if (parent != null && !parent.isDirectory() && !parent.mkdirs())
        return false;
      connection = open(url);
      if (connection.getResponseCode() != HttpURLConnection.HTTP_OK)
      {
        Logger.w(TAG, "HTTP " + connection.getResponseCode() + " for " + url);
        return false;
      }
      try (InputStream in = connection.getInputStream(); OutputStream out = new FileOutputStream(tmp))
      {
        final byte[] buffer = new byte[16384];
        int n;
        while ((n = in.read(buffer)) > 0)
          out.write(buffer, 0, n);
      }
      if (!startsWith(tmp, magic))
      {
        Logger.w(TAG, "Unexpected content from " + url);
        return false;
      }
      return tmp.renameTo(file);
    }
    catch (Exception e)
    {
      Logger.w(TAG, "Download failed: " + url, e);
      return false;
    }
    finally
    {
      if (connection != null)
        connection.disconnect();
      if (tmp.exists() && !tmp.delete())
        Logger.w(TAG, "Cannot delete " + tmp);
    }
  }

  @NonNull
  private static HttpURLConnection open(@NonNull String url) throws Exception
  {
    final HttpURLConnection connection = (HttpURLConnection) new URL(url).openConnection();
    connection.setConnectTimeout(15000);
    connection.setReadTimeout(60000);
    connection.setRequestProperty("User-Agent", "MapsAndFly");
    return connection;
  }

  private static boolean startsWith(@NonNull File file, @NonNull byte[] magic)
  {
    try (InputStream in = new FileInputStream(file))
    {
      final byte[] head = new byte[magic.length];
      return in.read(head) == magic.length && Arrays.equals(head, magic);
    }
    catch (Exception e)
    {
      return false;
    }
  }

  @NonNull
  private static byte[] readAll(@NonNull InputStream in) throws Exception
  {
    final ByteArrayOutputStream out = new ByteArrayOutputStream();
    final byte[] buffer = new byte[8192];
    int n;
    while ((n = in.read(buffer)) > 0)
      out.write(buffer, 0, n);
    return out.toByteArray();
  }

  @Nullable
  static String readString(@NonNull File file)
  {
    if (!file.exists())
      return null;
    try (InputStream in = new FileInputStream(file))
    {
      return new String(readAll(in), StandardCharsets.UTF_8);
    }
    catch (Exception e)
    {
      return null;
    }
  }

  static void writeString(@NonNull File file, @NonNull String text) throws Exception
  {
    final File parent = file.getParentFile();
    if (parent != null && !parent.isDirectory() && !parent.mkdirs())
      throw new Exception("Cannot create " + parent);
    try (OutputStream out = new FileOutputStream(file))
    {
      out.write(text.getBytes(StandardCharsets.UTF_8));
    }
  }

  static void deleteRecursively(@NonNull File file)
  {
    final File[] children = file.listFiles();
    if (children != null)
      for (File child : children)
        deleteRecursively(child);
    if (!file.delete())
      Logger.w(TAG, "Cannot delete " + file);
  }

  /** "2026-12-10T09:35:00Z" or "2026-12-10T09:35Z". */
  static long parseIsoUtc(@NonNull String text) throws ParseException
  {
    final String pattern = text.length() > 17 ? "yyyy-MM-dd'T'HH:mm:ss'Z'" : "yyyy-MM-dd'T'HH:mm'Z'";
    final SimpleDateFormat format = new SimpleDateFormat(pattern, Locale.US);
    format.setTimeZone(TimeZone.getTimeZone("UTC"));
    final java.util.Date date = format.parse(text);
    if (date == null)
      throw new ParseException(text, 0);
    return date.getTime();
  }
}
