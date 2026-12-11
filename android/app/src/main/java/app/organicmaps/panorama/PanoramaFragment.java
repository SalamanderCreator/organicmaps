package app.organicmaps.panorama;

import android.content.Context;
import android.hardware.GeomagneticField;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Bundle;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageButton;
import android.widget.TextView;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.core.view.ViewCompat;
import app.organicmaps.MwmApplication;
import app.organicmaps.R;
import app.organicmaps.base.BaseMwmFragment;
import app.organicmaps.sdk.panorama.Panorama;
import app.organicmaps.sdk.util.concurrency.UiThread;
import app.organicmaps.util.WindowInsetUtils.PaddingInsetsListener;

/**
 * Maps&Fly: the mountain panorama of a place (package G1). It turns with the compass, or by swiping.
 */
public class PanoramaFragment extends BaseMwmFragment implements SensorEventListener, PanoramaView.Listener
{
  static final String EXTRA_LAT = "lat";
  static final String EXTRA_LON = "lon";
  static final String EXTRA_OWN_POSITION = "own_position";
  /** The eye above the terrain by default, in meters (Marisa 2026-12-11). */
  public static final float DEFAULT_EYE_HEIGHT = 1.8f;

  // The last panorama survives a screen rotation: it takes seconds to compute.
  @Nullable
  private static Panorama sLast;
  private static double sLastLat = Double.NaN;
  private static double sLastLon = Double.NaN;
  private static float sLastEyeHeight = Float.NaN;

  private double mLat;
  private double mLon;
  private PanoramaView mView;
  private View mProgress;
  private TextView mStatus;
  private TextView mInfo;
  private ImageButton mCompassButton;
  @Nullable
  private SensorManager mSensorManager;
  @Nullable
  private Sensor mRotationSensor;
  private boolean mFollowCompass;
  private float mDeclination;
  private boolean mHasCompassHeading;
  @Nullable
  private Panorama mData;
  private final float[] mRotation = new float[9];

  @Nullable
  @Override
  public View onCreateView(@NonNull LayoutInflater inflater, @Nullable ViewGroup container,
                           @Nullable Bundle savedInstanceState)
  {
    return inflater.inflate(R.layout.fragment_panorama, container, false);
  }

  @Override
  public void onViewCreated(@NonNull View root, @Nullable Bundle savedInstanceState)
  {
    super.onViewCreated(root, savedInstanceState);
    Bundle args = requireArguments();
    mLat = args.getDouble(EXTRA_LAT);
    mLon = args.getDouble(EXTRA_LON);
    mView = root.findViewById(R.id.panorama_view);
    mView.setListener(this);
    mProgress = root.findViewById(R.id.panorama_progress);
    mStatus = root.findViewById(R.id.panorama_status);
    mInfo = root.findViewById(R.id.panorama_info);
    mCompassButton = root.findViewById(R.id.panorama_compass);
    ViewCompat.setOnApplyWindowInsetsListener(root, PaddingInsetsListener.excludeTop());

    mSensorManager = (SensorManager) requireContext().getSystemService(Context.SENSOR_SERVICE);
    if (mSensorManager != null)
      mRotationSensor = mSensorManager.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR);
    if (mRotationSensor == null)
      mCompassButton.setVisibility(View.GONE);
    mCompassButton.setOnClickListener(v -> setFollowCompass(!mFollowCompass));
    // At the own position the panorama turns with the phone, elsewhere it starts at the highest peak.
    mFollowCompass = mRotationSensor != null && args.getBoolean(EXTRA_OWN_POSITION);
    mCompassButton.setActivated(mFollowCompass);
    mDeclination = new GeomagneticField((float) mLat, (float) mLon, 0, System.currentTimeMillis()).getDeclination();

    if (sLast != null && sLastLat == mLat && sLastLon == mLon && sLastEyeHeight == getEyeHeight(requireContext()))
      onComputed(sLast);
    else
      compute();
  }

  public static float getEyeHeight(@NonNull Context context)
  {
    return MwmApplication.prefs(context).getFloat(context.getString(R.string.pref_panorama_eye_height),
                                                  DEFAULT_EYE_HEIGHT);
  }

  public static void setEyeHeight(@NonNull Context context, float meters)
  {
    MwmApplication.prefs(context).edit().putFloat(context.getString(R.string.pref_panorama_eye_height), meters).apply();
  }

  private void compute()
  {
    final double lat = mLat;
    final double lon = mLon;
    final float eyeHeight = getEyeHeight(requireContext());
    new Thread(() -> {
      final Panorama data = Panorama.nativeCompute(lat, lon, eyeHeight);
      UiThread.run(() -> {
        sLast = data;
        sLastLat = lat;
        sLastLon = lon;
        sLastEyeHeight = eyeHeight;
        if (isAdded() && getView() != null)
          onComputed(data);
      });
    }, "Panorama").start();
  }

  private void onComputed(@Nullable Panorama data)
  {
    mData = data;
    if (data == null)
    {
      mProgress.findViewById(R.id.panorama_spinner).setVisibility(View.GONE);
      mStatus.setText(R.string.panorama_no_terrain);
      return;
    }
    mProgress.setVisibility(View.GONE);
    mView.setPanorama(data);
    if (!mFollowCompass)
    {
      int highest = -1;
      for (int i = 0; i < data.peakAltitudes.length; ++i)
        if (highest < 0 || data.peakAltitudes[i] > data.peakAltitudes[highest])
          highest = i;
      if (highest >= 0)
        mView.setHeading(data.peakAzimuths[highest]);
    }
    showSummary();
  }

  private void showSummary()
  {
    if (mData == null)
      return;
    mInfo.setVisibility(View.VISIBLE);
    mInfo.setText(getString(R.string.panorama_summary, mData.peakNames.length, Math.round(mData.eyeAltitude)));
  }

  @Override
  public void onResume()
  {
    super.onResume();
    if (mFollowCompass)
      registerSensor();
  }

  @Override
  public void onPause()
  {
    super.onPause();
    unregisterSensor();
  }

  private void setFollowCompass(boolean follow)
  {
    if (mFollowCompass == follow)
      return;
    mFollowCompass = follow;
    mCompassButton.setActivated(follow);
    if (follow)
      registerSensor();
    else
      unregisterSensor();
  }

  private void registerSensor()
  {
    if (mSensorManager != null && mRotationSensor != null)
    {
      mHasCompassHeading = false;
      mSensorManager.registerListener(this, mRotationSensor, SensorManager.SENSOR_DELAY_GAME);
    }
  }

  private void unregisterSensor()
  {
    if (mSensorManager != null)
      mSensorManager.unregisterListener(this);
  }

  @Override
  public void onSensorChanged(SensorEvent event)
  {
    if (!mFollowCompass || mData == null)
      return;
    SensorManager.getRotationMatrixFromVector(mRotation, event.values);
    // The camera looks along the -Z axis of the phone; lying flat, its top points the way.
    double east = -mRotation[2];
    double north = -mRotation[5];
    double up = -mRotation[8];
    if (Math.abs(up) > 0.85)
    {
      east = mRotation[1];
      north = mRotation[4];
    }
    float heading = (float) Math.toDegrees(Math.atan2(east, north)) + mDeclination;
    if (!mHasCompassHeading)
    {
      mHasCompassHeading = true;
      mView.setHeading(heading);
      return;
    }
    // Smooth the shaking of the hand and of the sensor.
    float current = mView.getHeading();
    mView.setHeading(current + 0.25f * PanoramaView.wrap(heading - current));
  }

  @Override
  public void onAccuracyChanged(Sensor sensor, int accuracy)
  {}

  @Override
  public void onUserTurned()
  {
    setFollowCompass(false);
  }

  @Override
  public void onPeakSelected(int peak)
  {
    if (mData == null)
      return;
    if (peak < 0)
    {
      showSummary();
      return;
    }
    String distance = PanoramaView.formatDistance(mData.peakDistances[peak]);
    int azimuth = Math.round(mData.peakAzimuths[peak]) % 360;
    mInfo.setVisibility(View.VISIBLE);
    mInfo.setText(getString(R.string.panorama_peak_info, mData.peakNames[peak], Math.round(mData.peakAltitudes[peak]),
                            distance, azimuth));
  }
}
