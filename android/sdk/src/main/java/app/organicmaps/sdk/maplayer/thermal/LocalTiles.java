package app.organicmaps.sdk.maplayer.thermal;

import android.graphics.Bitmap;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import app.organicmaps.sdk.util.log.Logger;
import java.io.ByteArrayOutputStream;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import okhttp3.HttpUrl;
import okhttp3.Interceptor;
import okhttp3.MediaType;
import okhttp3.Protocol;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.ResponseBody;

/**
 * Maps&Fly: tiles made on the phone for the map overlay. The overlay downloads tiles through the
 * app's HttpClient, so a URL on {@link #HOST} is answered here instead of on the network:
 * http://mapsandfly.local/&lt;source&gt;/&lt;key…&gt;/{z}/{x}/{y}.png
 */
public final class LocalTiles
{
  private static final String TAG = LocalTiles.class.getSimpleName();
  public static final String HOST = "mapsandfly.local";
  public static final int TILE_SIZE = 256;

  public interface Source
  {
    /** Returns PNG bytes, or null for "no data here" (answered with a transparent tile). */
    @Nullable
    byte[] getTile(@NonNull List<String> key, int z, int x, int y) throws Exception;
  }

  private static final Map<String, Source> sSources = new ConcurrentHashMap<>();
  private static final MediaType PNG = MediaType.get("image/png");
  @Nullable
  private static volatile byte[] sEmptyTile;

  private LocalTiles() {}

  public static void register(@NonNull String name, @NonNull Source source)
  {
    sSources.put(name, source);
  }

  @NonNull
  public static String urlTemplate(@NonNull String source, @NonNull String... key)
  {
    final StringBuilder url = new StringBuilder("http://").append(HOST).append('/').append(source);
    for (String part : key)
      url.append('/').append(part);
    return url.append("/{z}/{x}/{y}.png").toString();
  }

  public static final Interceptor INTERCEPTOR = chain ->
  {
    final Request request = chain.request();
    final HttpUrl url = request.url();
    if (!HOST.equals(url.host()))
      return chain.proceed(request);

    int code = 200;
    byte[] body = null;
    final List<String> path = url.pathSegments();
    final Source source = path.isEmpty() ? null : sSources.get(path.get(0));
    if (source == null || path.size() < 4)
    {
      code = 404;
    }
    else
    {
      try
      {
        final int n = path.size();
        final int z = Integer.parseInt(path.get(n - 3));
        final int x = Integer.parseInt(path.get(n - 2));
        final int y = Integer.parseInt(path.get(n - 1).replace(".png", ""));
        body = source.getTile(path.subList(1, n - 3), z, x, y);
        if (body == null)
          body = emptyTile();
      }
      catch (Exception e)
      {
        Logger.w(TAG, "No tile for " + url, e);
        // 503 tells the overlay status "not available" without caching anything.
        code = 503;
      }
    }
    return new Response.Builder()
        .request(request)
        .protocol(Protocol.HTTP_1_1)
        .code(code)
        .message(code == 200 ? "OK" : "No tile")
        .body(ResponseBody.create(body != null ? body : new byte[0], PNG))
        .build();
  };

  @NonNull
  public static byte[] encodePng(@NonNull int[] argb)
  {
    final Bitmap bitmap = Bitmap.createBitmap(argb, TILE_SIZE, TILE_SIZE, Bitmap.Config.ARGB_8888);
    final ByteArrayOutputStream out = new ByteArrayOutputStream();
    bitmap.compress(Bitmap.CompressFormat.PNG, 100, out);
    bitmap.recycle();
    return out.toByteArray();
  }

  @NonNull
  private static byte[] emptyTile()
  {
    byte[] tile = sEmptyTile;
    if (tile == null)
    {
      tile = encodePng(new int[TILE_SIZE * TILE_SIZE]);
      sEmptyTile = tile;
    }
    return tile;
  }

  /** WGS84 latitude of the top edge of row |y| (or bottom edge of row y - 1) at zoom |z|. */
  public static double tileYToLat(double y, int z)
  {
    final double n = Math.PI - 2.0 * Math.PI * y / (1 << z);
    return Math.toDegrees(Math.atan(Math.sinh(n)));
  }

  public static double tileXToLon(double x, int z)
  {
    return x / (1 << z) * 360.0 - 180.0;
  }
}
