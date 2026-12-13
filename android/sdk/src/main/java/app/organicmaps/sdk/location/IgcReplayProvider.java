package app.organicmaps.sdk.location;

import android.location.Location;
import android.os.SystemClock;
import androidx.annotation.NonNull;
import androidx.core.location.LocationCompat;
import app.organicmaps.sdk.util.concurrency.UiThread;
import app.organicmaps.sdk.util.log.Logger;

/**
 * Maps&Fly E2: plays the fixes of an IGC file as the live position, faster than real time if wanted.
 * The fixes keep the flight's times, so the flight computer sees the real speeds and climb rates.
 */
class IgcReplayProvider extends BaseLocationProvider
{
  private static final String TAG = IgcReplayProvider.class.getSimpleName();
  // IGC files say nothing about the accuracy of a fix; a typical value of a good GPS fix.
  private static final float ACCURACY_METERS = 5.0f;
  private static final float ALTITUDE_ACCURACY_METERS = 10.0f;
  private static final long MIN_STEP_MS = 40;

  /** {time s, lat, lon, altitude or NaN} per fix, see FlightComputer.nativeReadIgc(). */
  @NonNull
  private final double[] mFixes;
  private int mNext = 0;
  private int mSpeed;
  private boolean mActive = false;
  private Location mPrev = null;
  private final Runnable mStep = this::step;

  IgcReplayProvider(@NonNull Listener listener, @NonNull double[] fixes, int speed)
  {
    super(listener);
    mFixes = fixes;
    mSpeed = speed;
  }

  @Override
  public void start(long interval)
  {
    Logger.i(TAG, "fixes = " + getFixCount() + " speed = " + mSpeed);
    if (mActive)
      throw new IllegalStateException("Already started");
    mActive = true;
    UiThread.runLater(mStep);
  }

  @Override
  public void stop()
  {
    Logger.i(TAG);
    mActive = false;
    UiThread.cancelDelayedTasks(mStep);
  }

  void setSpeed(int speed)
  {
    mSpeed = speed;
  }

  int getSpeed()
  {
    return mSpeed;
  }

  int getFixCount()
  {
    return mFixes.length / 4;
  }

  /** The number of fixes played so far. */
  int getPlayedCount()
  {
    return mNext;
  }

  boolean isFinished()
  {
    return mNext >= getFixCount();
  }

  private void step()
  {
    if (!mActive || isFinished())
      return;

    final int i = mNext * 4;
    final Location location = new Location(LocationUtils.FUSED_PROVIDER);
    location.setLatitude(mFixes[i + 1]);
    location.setLongitude(mFixes[i + 2]);
    location.setAccuracy(ACCURACY_METERS);
    final double altitude = mFixes[i + 3];
    if (!Double.isNaN(altitude))
    {
      // Already MSL: MslAltitudeConverter leaves a location with an MSL altitude as it is.
      location.setAltitude(altitude);
      LocationCompat.setMslAltitudeMeters(location, altitude);
      LocationCompat.setMslAltitudeAccuracyMeters(location, ALTITUDE_ACCURACY_METERS);
      LocationCompat.setVerticalAccuracyMeters(location, ALTITUDE_ACCURACY_METERS);
    }
    final long timeMs = Math.round(mFixes[i] * 1000);
    location.setTime(timeMs);
    location.setElapsedRealtimeNanos(SystemClock.elapsedRealtimeNanos());

    if (mPrev != null)
    {
      final double dt = (timeMs - mPrev.getTime()) / 1000.0;
      if (dt > 0)
        location.setSpeed((float) (mPrev.distanceTo(location) / dt));
      if (mPrev.distanceTo(location) > 1)
        location.setBearing((mPrev.bearingTo(location) + 360) % 360);
    }

    mListener.onLocationChanged(location);
    mPrev = location;
    ++mNext;

    if (isFinished())
    {
      Logger.i(TAG, "Finished the replay");
      return;
    }
    final long waitMs = Math.max(MIN_STEP_MS, Math.round((mFixes[mNext * 4] - mFixes[i]) * 1000 / mSpeed));
    UiThread.runLater(mStep, waitMs);
  }
}
