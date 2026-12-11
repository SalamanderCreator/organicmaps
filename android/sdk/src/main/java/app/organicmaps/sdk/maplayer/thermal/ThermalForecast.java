package app.organicmaps.sdk.maplayer.thermal;

import android.content.Context;
import android.content.SharedPreferences;
import androidx.annotation.MainThread;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.core.util.Consumer;
import androidx.lifecycle.LiveData;
import androidx.lifecycle.MutableLiveData;
import app.organicmaps.sdk.Framework;
import app.organicmaps.sdk.maplayer.radar.RainRadar;
import app.organicmaps.sdk.util.concurrency.ThreadPool;
import app.organicmaps.sdk.util.concurrency.UiThread;
import java.io.File;
import java.util.ArrayList;
import java.util.Calendar;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.TimeUnit;

/**
 * Maps&Fly F1/F2: thermal forecast maps over the map, in the overlay slot of the rain radar (one
 * of the two at a time). Sources: soaringmeteo.org (WRF, Alps and southern Germany) and EDL Soaring
 * (vertical speed per pressure level). Both are cached on the phone, "load day" fetches a whole day
 * for offline use.
 */
public final class ThermalForecast
{
  public static final String PREF_ENABLED = "ThermalEnabled";
  private static final String PREF_SOURCE = "ThermalSource";
  private static final String PREF_VARIABLE = "ThermalVariable";
  private static final String PREF_LEVEL = "ThermalEdlLevel";
  private static final String PREF_OPACITY = "ThermalOpacity";
  public static final String SOURCE_SOARINGMETEO = SoaringMeteo.NAME;
  public static final String SOURCE_EDL = Edl.NAME;
  public static final int DEFAULT_OPACITY = 60;
  // EDL hours shown, local time.
  private static final int EDL_FIRST_HOUR = 8;
  private static final int EDL_LAST_HOUR = 19;
  private static final int EDL_DAYS = 2;
  private static final long REFRESH_AFTER_MS = TimeUnit.HOURS.toMillis(1);

  public static final List<SoaringMeteo.Variable> SM_VARIABLES =
      List.of(SoaringMeteo.THERMAL_VELOCITY, SoaringMeteo.SOARING_LAYER_DEPTH, SoaringMeteo.XC_POTENTIAL,
              SoaringMeteo.CUMULUS_DEPTH, SoaringMeteo.CLOUDS_RAIN);

  public static final class State
  {
    public final boolean mEnabled;
    @NonNull
    public final String mSource;
    // Index into SM_VARIABLES, or into Edl.LEVELS_HPA for EDL.
    public final int mVariable;
    // Local midnight of each forecast day.
    @NonNull
    public final List<Long> mDays;
    public final int mDay;
    // UTC times of the hours of the selected day.
    @NonNull
    public final List<Long> mFrames;
    public final int mIndex;
    public final boolean mLoading;
    public final boolean mFailed;
    // Day download: done of total files, total 0 when none runs.
    public final int mDownloadDone;
    public final int mDownloadTotal;
    public final int mDownloadFailed;

    State(boolean enabled, @NonNull String source, int variable, @NonNull List<Long> days, int day,
          @NonNull List<Long> frames, int index, boolean loading, boolean failed, int downloadDone, int downloadTotal,
          int downloadFailed)
    {
      mEnabled = enabled;
      mSource = source;
      mVariable = variable;
      mDays = days;
      mDay = day;
      mFrames = frames;
      mIndex = index;
      mLoading = loading;
      mFailed = failed;
      mDownloadDone = downloadDone;
      mDownloadTotal = downloadTotal;
      mDownloadFailed = downloadFailed;
    }

    @NonNull
    State with(int day, @NonNull List<Long> frames, int index, boolean loading, boolean failed)
    {
      return new State(mEnabled, mSource, mVariable, mDays, day, frames, index, loading, failed, mDownloadDone,
                       mDownloadTotal, mDownloadFailed);
    }

    @NonNull
    State withDownload(int done, int total, int failed)
    {
      return new State(mEnabled, mSource, mVariable, mDays, mDay, mFrames, mIndex, mLoading, mFailed, done, total,
                       failed);
    }

    public boolean isEdl()
    {
      return SOURCE_EDL.equals(mSource);
    }
  }

  private static final MutableLiveData<State> sState = new MutableLiveData<>(new State(
      false, SOURCE_SOARINGMETEO, 0, Collections.emptyList(), -1, Collections.emptyList(), -1, false, false, 0, 0, 0));
  @Nullable
  private static SoaringMeteo sSoaringMeteo;
  @Nullable
  private static Edl sEdl;
  // soaringmeteo runs per day, same order as State.mDays.
  @NonNull
  private static List<SoaringMeteo.Run> sRuns = Collections.emptyList();
  private static long sLoadedAtMs;
  // Drops results of older loads once the source, day, hour or on/off changed.
  private static int sGeneration;
  private static int sDownloadGeneration;

  private ThermalForecast() {}

  @NonNull
  public static LiveData<State> getState()
  {
    return sState;
  }

  @NonNull
  private static State state()
  {
    final State state = sState.getValue();
    if (state == null)
      throw new IllegalStateException();
    return state;
  }

  private static void init(@NonNull Context context)
  {
    if (sSoaringMeteo != null)
      return;
    final File dir = new File(context.getApplicationContext().getFilesDir(), "thermal");
    sSoaringMeteo = new SoaringMeteo(dir);
    sEdl = new Edl(dir);
    LocalTiles.register(SoaringMeteo.NAME, sSoaringMeteo);
    LocalTiles.register(Edl.NAME, sEdl);
  }

  @NonNull
  private static SharedPreferences prefs(@NonNull Context context)
  {
    return context.getSharedPreferences(context.getPackageName() + "_preferences", Context.MODE_PRIVATE);
  }

  public static boolean isEnabled(@NonNull Context context)
  {
    return prefs(context).getBoolean(PREF_ENABLED, false);
  }

  public static int getOpacity(@NonNull Context context)
  {
    return prefs(context).getInt(PREF_OPACITY, DEFAULT_OPACITY);
  }

  @MainThread
  public static void setEnabled(@NonNull Context context, boolean enabled)
  {
    prefs(context).edit().putBoolean(PREF_ENABLED, enabled).apply();
    ++sGeneration;
    ++sDownloadGeneration;
    if (enabled)
    {
      // Both use the one overlay of the map.
      if (RainRadar.isEnabled(context))
        RainRadar.setEnabled(context, false);
      reload(context);
    }
    else
    {
      Framework.nativeSetTileOverlay("", 0, 0, false);
      sState.setValue(new State(false, getSource(context), 0, Collections.emptyList(), -1, Collections.emptyList(), -1,
                                false, false, 0, 0, 0));
    }
  }

  /** Called by the rain radar when it takes the overlay. */
  @MainThread
  public static void onOverlayTaken(@NonNull Context context)
  {
    if (isEnabled(context))
      setEnabled(context, false);
  }

  @MainThread
  public static void refreshIfStale(@NonNull Context context)
  {
    if (!isEnabled(context))
      return;
    final State state = state();
    if (!state.mEnabled || System.currentTimeMillis() - sLoadedAtMs > REFRESH_AFTER_MS)
      reload(context);
  }

  @NonNull
  private static String getSource(@NonNull Context context)
  {
    return prefs(context).getString(PREF_SOURCE, SOURCE_SOARINGMETEO);
  }

  private static int getVariable(@NonNull Context context, @NonNull String source)
  {
    final boolean edl = SOURCE_EDL.equals(source);
    final int value = prefs(context).getInt(edl ? PREF_LEVEL : PREF_VARIABLE, edl ? 1 : 0);
    final int count = edl ? Edl.LEVELS_HPA.length : SM_VARIABLES.size();
    return value >= 0 && value < count ? value : 0;
  }

  @MainThread
  public static void setSource(@NonNull Context context, @NonNull String source)
  {
    if (source.equals(state().mSource) && state().mEnabled)
      return;
    prefs(context).edit().putString(PREF_SOURCE, source).apply();
    ++sDownloadGeneration;
    if (isEnabled(context))
      reload(context);
  }

  @MainThread
  public static void setVariable(@NonNull Context context, int variable)
  {
    final State state = state();
    if (!state.mEnabled || variable == state.mVariable)
      return;
    prefs(context).edit().putInt(state.isEdl() ? PREF_LEVEL : PREF_VARIABLE, variable).apply();
    final State next = new State(true, state.mSource, variable, state.mDays, state.mDay, state.mFrames, state.mIndex,
                                 false, false, state.mDownloadDone, state.mDownloadTotal, state.mDownloadFailed);
    sState.setValue(next);
    show(context, next);
  }

  @MainThread
  public static void setOpacity(@NonNull Context context, int opacityPct)
  {
    prefs(context).edit().putInt(PREF_OPACITY, opacityPct).apply();
    final State state = state();
    if (state.mEnabled && state.mIndex >= 0)
      show(context, state);
  }

  @MainThread
  public static void selectDay(@NonNull Context context, int day)
  {
    final State state = state();
    if (!state.mEnabled || day < 0 || day >= state.mDays.size() || day == state.mDay)
      return;
    final List<Long> frames = makeFrames(state, day);
    final int index = defaultIndex(frames, state.mIndex >= 0 ? state.mFrames.get(state.mIndex) : 0);
    final State next = state.with(day, frames, index, false, false);
    sState.setValue(next);
    show(context, next);
  }

  @MainThread
  public static void selectFrame(@NonNull Context context, int index)
  {
    final State state = state();
    if (!state.mEnabled || index < 0 || index >= state.mFrames.size() || index == state.mIndex)
      return;
    final State next = state.with(state.mDay, state.mFrames, index, false, false);
    sState.setValue(next);
    show(context, next);
  }

  @MainThread
  private static void reload(@NonNull Context context)
  {
    init(context);
    final String source = getSource(context);
    final int variable = getVariable(context, source);
    final int generation = ++sGeneration;
    final State loading = new State(true, source, variable, Collections.emptyList(), -1, Collections.emptyList(), -1,
                                    true, false, 0, 0, 0);
    sState.setValue(loading);
    final Context appContext = context.getApplicationContext();
    final SoaringMeteo sm = sSoaringMeteo;
    final Edl edl = sEdl;
    ThreadPool.getWorker().execute(() -> {
      final List<Long> days = new ArrayList<>();
      List<SoaringMeteo.Run> runs = Collections.emptyList();
      final long today = startOfDay(System.currentTimeMillis());
      if (SOURCE_EDL.equals(source))
      {
        final List<Long> keepUtc = new ArrayList<>();
        for (int i = 0; i < EDL_DAYS; ++i)
        {
          final long day = addDays(today, i);
          days.add(day);
          for (int hour = EDL_FIRST_HOUR; hour <= EDL_LAST_HOUR; hour += EDL_LAST_HOUR - EDL_FIRST_HOUR)
            keepUtc.add(atHour(day, hour) / TimeUnit.DAYS.toMillis(1));
        }
        edl.deleteOtherDays(keepUtc);
      }
      else
      {
        final List<SoaringMeteo.Run> all = sm.loadRuns();
        runs = new ArrayList<>();
        for (SoaringMeteo.Run run : all)
        {
          final long day = startOfDay(run.mFirstMs);
          if (day < today)
            continue;
          runs.add(run);
          days.add(day);
        }
        if (!all.isEmpty())
          sm.deleteOldRuns(all);
      }
      final List<SoaringMeteo.Run> finalRuns = runs;
      UiThread.run(() -> onLoaded(appContext, generation, loading, days, finalRuns));
    });
  }

  @MainThread
  private static void onLoaded(@NonNull Context context, int generation, @NonNull State loading,
                               @NonNull List<Long> days, @NonNull List<SoaringMeteo.Run> runs)
  {
    if (generation != sGeneration)
      return;
    sRuns = runs;
    if (days.isEmpty())
    {
      Framework.nativeSetTileOverlay("", 0, 0, false);
      sState.setValue(new State(true, loading.mSource, loading.mVariable, days, -1, Collections.emptyList(), -1, false,
                                true, 0, 0, 0));
      return;
    }
    sLoadedAtMs = System.currentTimeMillis();
    final State withDays = new State(true, loading.mSource, loading.mVariable, days, 0, Collections.emptyList(), -1,
                                     false, false, 0, 0, 0);
    final List<Long> frames = makeFrames(withDays, 0);
    final State next = withDays.with(0, frames, defaultIndex(frames, System.currentTimeMillis()), false, false);
    sState.setValue(next);
    show(context, next);
  }

  @NonNull
  private static List<Long> makeFrames(@NonNull State state, int day)
  {
    final List<Long> frames = new ArrayList<>();
    if (state.isEdl())
    {
      for (int hour = EDL_FIRST_HOUR; hour <= EDL_LAST_HOUR; ++hour)
        frames.add(atHour(state.mDays.get(day), hour));
    }
    else if (day < sRuns.size())
    {
      final SoaringMeteo.Run run = sRuns.get(day);
      for (int hour = 0; hour <= run.mLatest; ++hour)
        frames.add(run.mFirstMs + TimeUnit.HOURS.toMillis(hour));
    }
    return frames;
  }

  // The same clock time as |timeMs| (or 13:00 for none), else the closest.
  private static int defaultIndex(@NonNull List<Long> frames, long timeMs)
  {
    if (frames.isEmpty())
      return -1;
    final Calendar want = Calendar.getInstance();
    want.setTimeInMillis(timeMs);
    final int wantHour = timeMs == 0 ? 13 : want.get(Calendar.HOUR_OF_DAY);
    int best = 0;
    int bestDistance = Integer.MAX_VALUE;
    for (int i = 0; i < frames.size(); ++i)
    {
      final Calendar c = Calendar.getInstance();
      c.setTimeInMillis(frames.get(i));
      final int d = Math.abs(c.get(Calendar.HOUR_OF_DAY) - wantHour);
      if (d < bestDistance)
      {
        bestDistance = d;
        best = i;
      }
    }
    return best;
  }

  private static void show(@NonNull Context context, @NonNull State state)
  {
    if (state.mIndex < 0)
      return;
    final long time = state.mFrames.get(state.mIndex);
    final int opacity = getOpacity(context);
    if (!state.isEdl())
    {
      final SoaringMeteo.Run run = sRuns.get(state.mDay);
      final int hour = (int) TimeUnit.MILLISECONDS.toHours(time - run.mFirstMs);
      final String url =
          LocalTiles.urlTemplate(SoaringMeteo.NAME, SoaringMeteo.tileKey(run, SM_VARIABLES.get(state.mVariable), hour));
      Framework.nativeSetTileOverlay(url, SoaringMeteo.MAX_ZOOM, opacity, false);
      return;
    }

    // EDL: the file of the hour first, then its zoom range is known.
    final int hPa = Edl.LEVELS_HPA[state.mVariable];
    final Edl edl = sEdl;
    final int generation = ++sGeneration;
    if (!edl.isDownloaded(time, hPa))
      sState.setValue(state.with(state.mDay, state.mFrames, state.mIndex, true, false));
    ThreadPool.getWorker().execute(() -> {
      final String fileName = Edl.fileName(time, hPa);
      final Edl.Info info = edl.ensure(time, hPa) ? edl.getInfo(fileName) : null;
      UiThread.run(() -> {
        if (generation != sGeneration)
          return;
        final State current = state();
        if (info == null)
        {
          Framework.nativeSetTileOverlay("", 0, 0, false);
          sState.setValue(current.with(current.mDay, current.mFrames, current.mIndex, false, true));
          return;
        }
        if (current.mLoading)
          sState.setValue(current.with(current.mDay, current.mFrames, current.mIndex, false, false));
        Framework.nativeSetTileOverlay(LocalTiles.urlTemplate(Edl.NAME, fileName), info.mMaxZoom, getOpacity(context),
                                       false);
      });
    });
  }

  /** Downloads all maps of the selected day for offline use; again stops it. */
  @MainThread
  public static void toggleDayDownload(@NonNull Context context)
  {
    final State state = state();
    if (!state.mEnabled || state.mDay < 0)
      return;
    final int generation = ++sDownloadGeneration;
    if (state.mDownloadTotal > 0 && state.mDownloadDone < state.mDownloadTotal)
    {
      sState.setValue(state.withDownload(0, 0, 0));
      return;
    }
    final Downloads.Progress progress = new Downloads.Progress() {
      @Override
      public void onProgress(int done, int total)
      {
        UiThread.run(() -> {
          if (generation == sDownloadGeneration)
            sState.setValue(state().withDownload(done, total, 0));
        });
      }

      @Override
      public boolean isCancelled()
      {
        return generation != sDownloadGeneration;
      }
    };
    final List<Long> frames = new ArrayList<>(state.mFrames);
    final SoaringMeteo.Run run = state.isEdl() ? null : sRuns.get(state.mDay);
    final boolean edl = state.isEdl();
    sState.setValue(state.withDownload(0, 1, 0));
    ThreadPool.getWorker().execute(() -> {
      int failed = 0;
      if (edl)
      {
        final int total = frames.size() * Edl.LEVELS_HPA.length;
        int done = 0;
        for (long time : frames)
        {
          for (int hPa : Edl.LEVELS_HPA)
          {
            if (progress.isCancelled())
              return;
            if (!sEdl.ensure(time, hPa))
              ++failed;
            progress.onProgress(++done, total);
          }
        }
      }
      else
      {
        failed = sSoaringMeteo.prefetch(run, SM_VARIABLES, progress);
      }
      final int finalFailed = failed;
      UiThread.run(() -> {
        if (generation != sDownloadGeneration)
          return;
        final State current = state();
        sState.setValue(current.withDownload(current.mDownloadTotal, current.mDownloadTotal, finalFailed));
      });
    });
  }

  /**
   * The forecast value at the place, as text (e.g. "1.5–1.75 m/s" or "+1.2 m/s"), or null without
   * data. The callback runs on the UI thread.
   */
  @MainThread
  public static void requestValueAt(double lat, double lon, @NonNull Consumer<String> callback)
  {
    final State state = state();
    if (!state.mEnabled || state.mIndex < 0)
      return;
    final long time = state.mFrames.get(state.mIndex);
    final SoaringMeteo.Run run = state.isEdl() ? null : sRuns.get(state.mDay);
    final State snapshot = state;
    ThreadPool.getWorker().execute(() -> {
      String text = null;
      if (snapshot.isEdl())
      {
        final double value = sEdl.valueAt(Edl.fileName(time, Edl.LEVELS_HPA[snapshot.mVariable]), lat, lon);
        if (!Double.isNaN(value))
          text = String.format(Locale.getDefault(), "%+.1f m/s", value);
      }
      else
      {
        final SoaringMeteo.Variable variable = SM_VARIABLES.get(snapshot.mVariable);
        final int hour = (int) TimeUnit.MILLISECONDS.toHours(time - run.mFirstMs);
        final int cls = sSoaringMeteo.classAt(run, variable, hour, lat, lon);
        if (cls >= 0)
          text = classLabel(variable, cls);
      }
      final String result = text;
      UiThread.run(() -> callback.accept(result));
    });
  }

  /** The colour scale of the EDL hour shown, read from its tiles; empty until the file is there. */
  @MainThread
  public static void requestEdlLegend(@NonNull Consumer<List<Edl.LegendEntry>> callback)
  {
    final State state = state();
    if (!state.mEnabled || !state.isEdl() || state.mIndex < 0)
      return;
    final String fileName = Edl.fileName(state.mFrames.get(state.mIndex), Edl.LEVELS_HPA[state.mVariable]);
    ThreadPool.getWorker().execute(() -> {
      final List<Edl.LegendEntry> legend = sEdl.legend(fileName);
      UiThread.run(() -> callback.accept(legend));
    });
  }

  /** "1.25–1.5 m/s", "≤ 0.25 m/s", "> 2.5 m/s"; rain classes of clouds-rain as mm/h. */
  @NonNull
  public static String classLabel(@NonNull SoaringMeteo.Variable variable, int cls)
  {
    final double[] limits = variable.mLimits;
    final boolean rain = variable == SoaringMeteo.CLOUDS_RAIN && limits[cls] > 100;
    final double offset = rain ? 100 : 0;
    final String unit = rain ? "mm/h" : variable.mUnit;
    final double low = cls > 0 ? limits[cls - 1] : Double.NaN;
    // The colour classes hold values up to their limit; the last one also everything above.
    if (cls == 0 || (rain && low <= 100))
      return "≤ " + format(limits[cls] - offset) + " " + unit;
    if (cls == limits.length - 1)
      return "> " + format(low - offset) + " " + unit;
    return format(low - offset) + "–" + format(limits[cls] - offset) + " " + unit;
  }

  @NonNull
  private static String format(double value)
  {
    if (value == Math.rint(value))
      return String.valueOf((long) value);
    return String.format(Locale.getDefault(), "%s", value);
  }

  private static long startOfDay(long timeMs)
  {
    final Calendar c = Calendar.getInstance();
    c.setTimeInMillis(timeMs);
    c.set(Calendar.HOUR_OF_DAY, 0);
    c.set(Calendar.MINUTE, 0);
    c.set(Calendar.SECOND, 0);
    c.set(Calendar.MILLISECOND, 0);
    return c.getTimeInMillis();
  }

  private static long addDays(long dayMs, int days)
  {
    final Calendar c = Calendar.getInstance();
    c.setTimeInMillis(dayMs);
    c.add(Calendar.DAY_OF_MONTH, days);
    return c.getTimeInMillis();
  }

  private static long atHour(long dayMs, int hour)
  {
    final Calendar c = Calendar.getInstance();
    c.setTimeInMillis(dayMs);
    c.set(Calendar.HOUR_OF_DAY, hour);
    return c.getTimeInMillis();
  }
}
