package app.organicmaps.maplayer;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.text.format.DateFormat;
import android.text.format.DateUtils;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.TextView;
import androidx.annotation.NonNull;
import androidx.core.widget.TextViewCompat;
import androidx.lifecycle.LifecycleOwner;
import app.organicmaps.R;
import app.organicmaps.sdk.Framework;
import app.organicmaps.sdk.maplayer.thermal.Edl;
import app.organicmaps.sdk.maplayer.thermal.SoaringMeteo;
import app.organicmaps.sdk.maplayer.thermal.ThermalForecast;
import app.organicmaps.util.UiUtils;
import com.google.android.material.chip.Chip;
import com.google.android.material.chip.ChipGroup;
import com.google.android.material.slider.Slider;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;

/** Maps&Fly F1/F2: the thermal forecast panel on the map (source, day, map, hour, legend). */
public class ThermalPanel
{
  private static final int[] SM_NAMES = {R.string.thermal_var_velocity, R.string.thermal_var_depth,
                                         R.string.thermal_var_xc, R.string.thermal_var_cumulus,
                                         R.string.thermal_var_clouds};
  private static final long PLAY_STEP_MS = 1000;
  private static final long PLAY_END_PAUSE_MS = 2000;
  private static final long PLAY_POLL_MS = 100;
  private static final long PLAY_MAX_WAIT_MS = 10000;

  @NonNull
  private final View mPanel;
  @NonNull
  private final Context mContext;
  @NonNull
  private final TextView mTime;
  @NonNull
  private final TextView mCredit;
  @NonNull
  private final ChipGroup mSources;
  @NonNull
  private final ChipGroup mDays;
  @NonNull
  private final ChipGroup mVariables;
  @NonNull
  private final Slider mSlider;
  @NonNull
  private final TextView mStatus;
  @NonNull
  private final ImageButton mPlay;
  @NonNull
  private final ImageButton mDownload;
  @NonNull
  private final View mLegend;
  @NonNull
  private final LinearLayout mLegendScale;
  @NonNull
  private ThermalForecast.State mState;
  // Set while chips are rebuilt, so their listeners do not select anything.
  private boolean mBinding;
  // What the chips were built for, to rebuild them only on a change.
  private String mBuiltSource = "";
  private List<Long> mBuiltDays = new ArrayList<>();
  private String mBuiltLegend = "";
  private String mValue;
  private boolean mPlaying;
  private boolean mLoadingFrame;
  private long mFrameShownAt;
  private final Handler mHandler = new Handler(Looper.getMainLooper());

  private final Runnable mPlayer = new Runnable() {
    @Override
    public void run()
    {
      if (!mPlaying || mState.mIndex < 0)
        return;
      final long waited = SystemClock.elapsedRealtime() - mFrameShownAt;
      if ((mState.mLoading || Framework.nativeGetTileOverlayStats()[3] > 0) && waited < PLAY_MAX_WAIT_MS)
      {
        mLoadingFrame = true;
        mHandler.postDelayed(this, PLAY_POLL_MS);
        return;
      }
      if (mLoadingFrame)
      {
        mLoadingFrame = false;
        mHandler.postDelayed(this, PLAY_STEP_MS);
        return;
      }
      final int last = mState.mFrames.size() - 1;
      final int next = mState.mIndex >= last ? 0 : mState.mIndex + 1;
      ThermalForecast.selectFrame(mContext, next);
      mFrameShownAt = SystemClock.elapsedRealtime();
      mHandler.postDelayed(this, next == last ? PLAY_END_PAUSE_MS : PLAY_STEP_MS);
    }
  };

  // The value under the map centre follows the map once a second.
  private final Runnable mValueUpdater = new Runnable() {
    @Override
    public void run()
    {
      if (!UiUtils.isVisible(mPanel))
        return;
      final double[] center = Framework.nativeGetScreenRectCenter();
      ThermalForecast.requestValueAt(center[0], center[1], value -> {
        mValue = value;
        showStatus();
      });
      mHandler.postDelayed(this, 1000);
    }
  };

  public ThermalPanel(@NonNull View panel, @NonNull LifecycleOwner owner, @NonNull Runnable onClosed)
  {
    mPanel = panel;
    mContext = panel.getContext();
    mTime = panel.findViewById(R.id.thermal_time);
    mCredit = panel.findViewById(R.id.thermal_credit);
    mSources = panel.findViewById(R.id.thermal_sources);
    mDays = panel.findViewById(R.id.thermal_days);
    mVariables = panel.findViewById(R.id.thermal_variables);
    mSlider = panel.findViewById(R.id.thermal_slider);
    mStatus = panel.findViewById(R.id.thermal_status);
    mPlay = panel.findViewById(R.id.thermal_play);
    mDownload = panel.findViewById(R.id.thermal_download);
    mLegend = panel.findViewById(R.id.thermal_legend);
    mLegendScale = panel.findViewById(R.id.thermal_legend_scale);
    mState = ThermalForecast.getState().getValue();

    mPlay.setOnClickListener(v -> setPlaying(!mPlaying));
    mDownload.setOnClickListener(v -> ThermalForecast.toggleDayDownload(mContext));
    panel.findViewById(R.id.thermal_legend_button)
        .setOnClickListener(v -> UiUtils.showIf(!UiUtils.isVisible(mLegend), mLegend));
    panel.findViewById(R.id.thermal_close).setOnClickListener(v -> {
      setPlaying(false);
      ThermalForecast.setEnabled(mContext, false);
      onClosed.run();
    });

    addChip(mSources, "SoaringMeteo", 0);
    addChip(mSources, "EDL", 1);
    mSources.setOnCheckedStateChangeListener((group, ids) -> {
      if (mBinding || ids.isEmpty())
        return;
      setPlaying(false);
      ThermalForecast.setSource(
          mContext, tagOf(group, ids.get(0)) == 1 ? ThermalForecast.SOURCE_EDL : ThermalForecast.SOURCE_SOARINGMETEO);
    });
    mDays.setOnCheckedStateChangeListener((group, ids) -> {
      if (!mBinding && !ids.isEmpty())
        ThermalForecast.selectDay(mContext, tagOf(group, ids.get(0)));
    });
    mVariables.setOnCheckedStateChangeListener((group, ids) -> {
      if (!mBinding && !ids.isEmpty())
        ThermalForecast.setVariable(mContext, tagOf(group, ids.get(0)));
    });

    mSlider.addOnChangeListener((slider, value, fromUser) -> {
      if (fromUser)
        showTime((int) value);
    });
    mSlider.addOnSliderTouchListener(new Slider.OnSliderTouchListener() {
      @Override
      public void onStartTrackingTouch(@NonNull Slider slider)
      {
        setPlaying(false);
      }

      @Override
      public void onStopTrackingTouch(@NonNull Slider slider)
      {
        ThermalForecast.selectFrame(mContext, (int) slider.getValue());
      }
    });

    final Slider opacity = panel.findViewById(R.id.thermal_opacity);
    final TextView opacityLabel = panel.findViewById(R.id.thermal_opacity_label);
    final int current = ThermalForecast.getOpacity(mContext);
    opacity.setValue(Math.max(10, Math.min(100, current / 5 * 5)));
    opacityLabel.setText(opacityText(current));
    opacity.addOnChangeListener((slider, value, fromUser) -> opacityLabel.setText(opacityText((int) value)));
    opacity.addOnSliderTouchListener(new Slider.OnSliderTouchListener() {
      @Override
      public void onStartTrackingTouch(@NonNull Slider slider)
      {}

      @Override
      public void onStopTrackingTouch(@NonNull Slider slider)
      {
        ThermalForecast.setOpacity(mContext, (int) slider.getValue());
      }
    });

    ThermalForecast.getState().observe(owner, this::update);
  }

  private void update(@NonNull ThermalForecast.State state)
  {
    final boolean wasVisible = UiUtils.isVisible(mPanel);
    mState = state;
    UiUtils.showIf(state.mEnabled, mPanel);
    if (!state.mEnabled || state.mIndex < 0)
      setPlaying(false);
    if (!state.mEnabled)
      return;
    if (!wasVisible)
    {
      mHandler.removeCallbacks(mValueUpdater);
      mHandler.postDelayed(mValueUpdater, 500);
    }

    mBinding = true;
    mSources.check(mSources.getChildAt(state.isEdl() ? 1 : 0).getId());
    if (!state.mSource.equals(mBuiltSource))
    {
      mBuiltSource = state.mSource;
      mVariables.removeAllViews();
      if (state.isEdl())
      {
        for (int i = 0; i < Edl.LEVELS_HPA.length; ++i)
          addChip(mVariables, mContext.getString(R.string.thermal_edl_level, Edl.LEVELS_HPA[i], Edl.LEVELS_HEIGHT_M[i]),
                  i);
      }
      else
      {
        for (int i = 0; i < SM_NAMES.length; ++i)
          addChip(mVariables, mContext.getString(SM_NAMES[i]), i);
      }
    }
    if (mVariables.getChildCount() > state.mVariable)
      mVariables.check(mVariables.getChildAt(state.mVariable).getId());
    if (!state.mDays.equals(mBuiltDays))
    {
      mBuiltDays = state.mDays;
      mDays.removeAllViews();
      for (int i = 0; i < state.mDays.size(); ++i)
        addChip(mDays, dayLabel(state.mDays.get(i)), i);
    }
    if (state.mDay >= 0 && state.mDay < mDays.getChildCount())
      mDays.check(mDays.getChildAt(state.mDay).getId());
    mBinding = false;

    mCredit.setText(state.isEdl() ? R.string.thermal_credit_edl : R.string.thermal_credit_soaringmeteo);
    mDownload.setImageResource(state.mDownloadTotal > 0 && state.mDownloadDone < state.mDownloadTotal
                                   ? R.drawable.ic_close
                                   : R.drawable.ic_download);
    showLegend(state);

    final boolean ready = state.mIndex >= 0;
    UiUtils.showIf(ready && state.mFrames.size() > 1, mSlider, mPlay);
    if (!ready)
    {
      mTime.setText(state.mFailed ? R.string.thermal_failed : R.string.thermal_loading);
      mValue = null;
      showStatus();
      return;
    }
    mSlider.setValueFrom(0);
    mSlider.setValueTo(Math.max(1, state.mFrames.size() - 1));
    mSlider.setValue(state.mIndex);
    showTime(state.mIndex);
    showStatus();
  }

  private void showTime(int index)
  {
    if (index < 0 || index >= mState.mFrames.size())
      return;
    final String clock = DateFormat.getTimeFormat(mContext).format(new Date(mState.mFrames.get(index)));
    if (mState.mFailed)
      mTime.setText(mContext.getString(R.string.thermal_hour_missing, clock));
    else if (mState.mLoading)
      mTime.setText(mContext.getString(R.string.thermal_hour_loading, clock));
    else
      mTime.setText(clock);
  }

  private void showStatus()
  {
    final StringBuilder text = new StringBuilder();
    if (mState.mIndex >= 0 && !mState.mFailed)
      text.append(mContext.getString(R.string.thermal_value_at_center,
                                     mValue != null ? mValue : mContext.getString(R.string.thermal_no_value)));
    if (mState.mDownloadTotal > 0)
    {
      if (text.length() > 0)
        text.append('\n');
      if (mState.mDownloadDone < mState.mDownloadTotal)
        text.append(mContext.getString(R.string.thermal_downloading, mState.mDownloadDone, mState.mDownloadTotal));
      else if (mState.mDownloadFailed > 0)
        text.append(mContext.getString(R.string.thermal_downloaded_partly, mState.mDownloadFailed));
      else
        text.append(mContext.getString(R.string.thermal_downloaded));
    }
    mStatus.setText(text);
  }

  private void showLegend(@NonNull ThermalForecast.State state)
  {
    final String key = state.mSource + state.mVariable;
    if (key.equals(mBuiltLegend))
      return;
    mBuiltLegend = key;
    mLegendScale.removeAllViews();
    if (state.isEdl())
    {
      mLegendScale.addView(createText(mContext.getString(R.string.thermal_legend_edl), true));
      return;
    }
    final SoaringMeteo.Variable variable = ThermalForecast.SM_VARIABLES.get(state.mVariable);
    final float density = mContext.getResources().getDisplayMetrics().density;
    for (int i = 0; i < variable.mColors.length; ++i)
    {
      final LinearLayout row = new LinearLayout(mContext);
      row.setOrientation(LinearLayout.HORIZONTAL);
      row.setGravity(Gravity.CENTER_VERTICAL);
      final View swatch = new View(mContext);
      // Transparent classes as a light grey frame.
      final int color = variable.mColors[i];
      swatch.setBackgroundColor((color >>> 24) == 0 ? 0x22808080 : color | 0xff000000);
      final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams((int) (24 * density), (int) (12 * density));
      lp.setMarginEnd((int) (8 * density));
      row.addView(swatch, lp);
      row.addView(createText(ThermalForecast.classLabel(variable, i), false));
      mLegendScale.addView(row);
    }
    if (variable == SoaringMeteo.THERMAL_VELOCITY)
      mLegendScale.addView(createText(mContext.getString(R.string.thermal_legend_velocity_note), false));
  }

  @NonNull
  private TextView createText(@NonNull String text, boolean secondary)
  {
    final TextView view = new TextView(mContext);
    TextViewCompat.setTextAppearance(view, R.style.MwmTextAppearance_Body4);
    final android.content.res.TypedArray attrs = mContext.obtainStyledAttributes(
        new int[] {secondary ? android.R.attr.textColorSecondary : android.R.attr.textColorPrimary});
    view.setTextColor(attrs.getColorStateList(0));
    attrs.recycle();
    view.setText(text);
    return view;
  }

  @NonNull
  private String dayLabel(long dayMs)
  {
    if (DateUtils.isToday(dayMs))
      return mContext.getString(R.string.thermal_today);
    if (DateUtils.isToday(dayMs - DateUtils.DAY_IN_MILLIS))
      return mContext.getString(R.string.thermal_tomorrow);
    return DateFormat.format("EEE d.M.", dayMs).toString();
  }

  @NonNull
  private String opacityText(int percent)
  {
    return mContext.getString(R.string.layer_opacity) + " " + percent + " %";
  }

  private void addChip(@NonNull ChipGroup group, @NonNull String text, int tag)
  {
    final Chip chip = new Chip(mContext);
    chip.setText(text);
    chip.setTag(tag);
    chip.setCheckable(true);
    chip.setCheckedIconVisible(false);
    chip.setEnsureMinTouchTargetSize(false);
    chip.setId(View.generateViewId());
    group.addView(chip,
                  new ViewGroup.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
  }

  private static int tagOf(@NonNull ChipGroup group, int id)
  {
    final View chip = group.findViewById(id);
    return chip != null && chip.getTag() instanceof Integer tag ? tag : 0;
  }

  private void setPlaying(boolean playing)
  {
    mPlaying = playing;
    mHandler.removeCallbacks(mPlayer);
    mLoadingFrame = false;
    mPlay.setImageResource(playing ? R.drawable.ic_pause : R.drawable.ic_play);
    mPlay.setContentDescription(mContext.getString(playing ? R.string.rain_radar_pause : R.string.rain_radar_play));
    if (playing)
    {
      mFrameShownAt = SystemClock.elapsedRealtime();
      mPlayer.run();
    }
  }
}
