package app.organicmaps.sdk.panorama;

import androidx.annotation.Keep;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.annotation.WorkerThread;

/**
 * Maps&Fly: the mountain panorama of a viewpoint from the downloaded terrain and maps, see terrain/panorama.hpp.
 * <p>
 * The view directions are columns {@link #azimuthStep} degrees apart, from north clockwise. A column holds
 * pieces of visible terrain from its bottom upwards: piece i reaches up to {@link #spanAngles}[i] (elevation
 * angle in degrees) and lies {@link #spanDistances}[i] meters away. {@link #spanEdges}[i] marks a piece that
 * rises behind a nearer ridge, so the top of the piece below is a ridge line.
 */
@Keep
public final class Panorama
{
  public final float eyeAltitude;
  public final float azimuthStep;
  /** The pieces of column c are columnStarts[c] until columnStarts[c + 1]. */
  @NonNull
  public final int[] columnStarts;
  @NonNull
  public final float[] bottoms;
  @NonNull
  public final float[] spanAngles;
  @NonNull
  public final float[] spanDistances;
  @NonNull
  public final boolean[] spanEdges;

  /** The visible named peaks. */
  @NonNull
  public final String[] peakNames;
  @NonNull
  public final float[] peakAzimuths;
  @NonNull
  public final float[] peakAngles;
  @NonNull
  public final float[] peakDistances;
  @NonNull
  public final float[] peakAltitudes;
  @NonNull
  public final double[] peakLats;
  @NonNull
  public final double[] peakLons;

  // Called from JNI.
  @SuppressWarnings("unused")
  public Panorama(float eyeAltitude, float azimuthStep, @NonNull int[] columnStarts, @NonNull float[] bottoms,
                  @NonNull float[] spanAngles, @NonNull float[] spanDistances, @NonNull boolean[] spanEdges,
                  @NonNull String[] peakNames, @NonNull float[] peakAzimuths, @NonNull float[] peakAngles,
                  @NonNull float[] peakDistances, @NonNull float[] peakAltitudes, @NonNull double[] peakLats,
                  @NonNull double[] peakLons)
  {
    this.eyeAltitude = eyeAltitude;
    this.azimuthStep = azimuthStep;
    this.columnStarts = columnStarts;
    this.bottoms = bottoms;
    this.spanAngles = spanAngles;
    this.spanDistances = spanDistances;
    this.spanEdges = spanEdges;
    this.peakNames = peakNames;
    this.peakAzimuths = peakAzimuths;
    this.peakAngles = peakAngles;
    this.peakDistances = peakDistances;
    this.peakAltitudes = peakAltitudes;
    this.peakLats = peakLats;
    this.peakLons = peakLons;
  }

  public int getColumnCount()
  {
    return bottoms.length;
  }

  /**
   * Seconds of terrain reading: call it off the UI thread.
   *
   * @param eyeAltitude meters above sea level if hasEyeAltitude, else the terrain height + 2 m
   * @return null without downloaded terrain at the viewpoint
   */
  @WorkerThread
  @Nullable
  public static native Panorama nativeCompute(double lat, double lon, boolean hasEyeAltitude, double eyeAltitude);
}
