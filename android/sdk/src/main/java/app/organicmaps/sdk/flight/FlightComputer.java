package app.organicmaps.sdk.flight;

import androidx.annotation.NonNull;

/**
 * Maps&Fly E2: the XCSoar flight computer in the core (libs/flight). It gets every position the map gets,
 * real or replayed, and computes on its own thread.
 */
public final class FlightComputer
{
  private FlightComputer() {}

  /** Raw values for the developer view, one per line (German). */
  @NonNull
  public static native String nativeGetStateText();

  public static native boolean nativeIsFlying();

  /** Forgets the current flight, e.g. before a replay. */
  public static native void nativeResetFlight();

  /**
   * The fixes of an IGC file as {time in seconds since 1970, lat, lon, MSL altitude or NaN} quadruples.
   * Empty if the file has no valid fix.
   */
  @NonNull
  public static native double[] nativeReadIgc(@NonNull String content);
}
