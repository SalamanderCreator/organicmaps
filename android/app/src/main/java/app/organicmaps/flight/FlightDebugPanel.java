package app.organicmaps.flight;

import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.TextView;
import android.widget.Toast;
import androidx.activity.ComponentActivity;
import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import app.organicmaps.MwmApplication;
import app.organicmaps.R;
import app.organicmaps.sdk.flight.FlightComputer;
import app.organicmaps.sdk.location.LocationHelper;
import app.organicmaps.sdk.util.concurrency.UiThread;
import app.organicmaps.sdk.util.log.Logger;
import com.google.android.material.button.MaterialButton;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

/**
 * Maps&Fly E2: developer view of the XCSoar flight computer (search "?flug"). Shows its raw values once a
 * second and plays an IGC file as the live position, so the map follows the flight.
 */
public final class FlightDebugPanel
{
  private static final String TAG = FlightDebugPanel.class.getSimpleName();
  private static final long REFRESH_MS = 1000;
  private static final int[] SPEEDS = {1, 4, 16, 64};
  // A day of 1 s fixes is about 3 MB; anything much larger is not an IGC file.
  private static final int MAX_FILE_BYTES = 20 * 1024 * 1024;

  @NonNull
  private final ComponentActivity mActivity;
  @NonNull
  private final View mPanel;
  @NonNull
  private final TextView mValues;
  @NonNull
  private final TextView mReplay;
  @NonNull
  private final MaterialButton mSpeed;
  @NonNull
  private final MaterialButton mStop;
  @NonNull
  private final ActivityResultLauncher<String[]> mPicker;
  private final Handler mHandler = new Handler(Looper.getMainLooper());
  private final Runnable mRefresh = this::refresh;
  private int mSpeedIndex = 2;

  /** Must be created before the activity is started, like any activity result launcher. */
  public FlightDebugPanel(@NonNull View panel, @NonNull ComponentActivity activity)
  {
    mActivity = activity;
    mPanel = panel;
    mValues = panel.findViewById(R.id.flight_debug_values);
    mReplay = panel.findViewById(R.id.flight_debug_replay);
    mSpeed = panel.findViewById(R.id.flight_debug_speed);
    mStop = panel.findViewById(R.id.flight_debug_stop);
    mPicker = activity.registerForActivityResult(new ActivityResultContracts.OpenDocument(), this::onPicked);

    panel.findViewById(R.id.flight_debug_close).setOnClickListener(v -> hide());
    // IGC files have no registered MIME type: most file pickers offer them as octet-stream or text.
    panel.findViewById(R.id.flight_debug_open)
        .setOnClickListener(v -> mPicker.launch(new String[] {"application/octet-stream", "text/plain", "*/*"}));
    mSpeed.setOnClickListener(v -> {
      mSpeedIndex = (mSpeedIndex + 1) % SPEEDS.length;
      getLocationHelper().setIgcReplaySpeed(SPEEDS[mSpeedIndex]);
      refresh();
    });
    mStop.setOnClickListener(v -> {
      getLocationHelper().stopIgcReplay();
      FlightComputer.nativeResetFlight();
      refresh();
    });
  }

  public void show()
  {
    mPanel.setVisibility(View.VISIBLE);
    refresh();
  }

  public void hide()
  {
    mPanel.setVisibility(View.GONE);
    mHandler.removeCallbacks(mRefresh);
  }

  @NonNull
  private LocationHelper getLocationHelper()
  {
    return MwmApplication.from(mActivity).getLocationHelper();
  }

  private void refresh()
  {
    mHandler.removeCallbacks(mRefresh);
    if (mPanel.getVisibility() != View.VISIBLE)
      return;

    mValues.setText(FlightComputer.nativeGetStateText());
    mSpeed.setText(mActivity.getString(R.string.flight_debug_speed, SPEEDS[mSpeedIndex]));
    final int[] progress = getLocationHelper().getIgcReplayProgress();
    mStop.setVisibility(progress != null ? View.VISIBLE : View.GONE);
    if (progress != null)
    {
      mReplay.setVisibility(View.VISIBLE);
      mReplay.setText(progress[0] >= progress[1]
                          ? mActivity.getString(R.string.flight_debug_replay_done, progress[1])
                          : mActivity.getString(R.string.flight_debug_replay_progress, progress[0], progress[1]));
    }
    else
      mReplay.setVisibility(View.GONE);
    mHandler.postDelayed(mRefresh, REFRESH_MS);
  }

  private void onPicked(@Nullable Uri uri)
  {
    if (uri == null)
      return;
    new Thread(() -> {
      double[] fixes = null;
      try (InputStream input = mActivity.getContentResolver().openInputStream(uri))
      {
        if (input != null)
          fixes = FlightComputer.nativeReadIgc(readText(input));
      }
      catch (IOException | SecurityException e)
      {
        Logger.e(TAG, "Cannot read " + uri, e);
      }
      final double[] result = fixes;
      UiThread.run(() -> startReplay(result));
    }, "IgcReader").start();
  }

  private void startReplay(@Nullable double[] fixes)
  {
    if (fixes == null || fixes.length == 0)
    {
      Toast.makeText(mActivity, R.string.flight_debug_igc_invalid, Toast.LENGTH_LONG).show();
      return;
    }
    FlightComputer.nativeResetFlight();
    getLocationHelper().startIgcReplay(fixes, SPEEDS[mSpeedIndex]);
    show();
  }

  @NonNull
  private static String readText(@NonNull InputStream input) throws IOException
  {
    final ByteArrayOutputStream bytes = new ByteArrayOutputStream();
    final byte[] buffer = new byte[64 * 1024];
    int read;
    while ((read = input.read(buffer)) > 0)
    {
      bytes.write(buffer, 0, read);
      if (bytes.size() > MAX_FILE_BYTES)
        throw new IOException("File too large for an IGC file");
    }
    // IGC files are ASCII; Latin-1 keeps every byte one character.
    return bytes.toString(StandardCharsets.ISO_8859_1.name());
  }
}
