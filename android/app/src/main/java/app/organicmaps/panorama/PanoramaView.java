package app.organicmaps.panorama;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Shader;
import android.util.AttributeSet;
import android.view.GestureDetector;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import app.organicmaps.sdk.panorama.Panorama;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

/**
 * Maps&Fly: draws a {@link Panorama} like the udeuschle.de panoramas: the terrain colored by its distance, the
 * ridge lines and the names of the visible peaks. Swipe to turn and tilt, pinch to zoom.
 */
public class PanoramaView extends View
{
  public interface Listener
  {
    /** The user turned the view by hand. */
    void onUserTurned();

    void onPeakSelected(int peak);
  }

  private static final float MIN_FOV = 8;
  private static final float MAX_FOV = 200;
  private static final String[] DIRECTIONS = {"N", "NO", "O", "SO", "S", "SW", "W", "NW"};
  // Colors of the terrain by distance: near, middle and far.
  private static final int NEAR = 0xFF5B7A45;
  private static final int MIDDLE = 0xFF7D8DA3;
  private static final int FAR = 0xFFCAD5E2;
  private static final float NEAR_DISTANCE = 500;
  private static final float FAR_DISTANCE = 150000;

  @Nullable
  private Panorama mData;
  // Per column the ridge lines: the elevation angle and the distance of the terrain below them, the last one is
  // the horizon.
  private float[][] mEdgeAngles = new float[0][];
  private float[][] mEdgeDistances = new float[0][];
  private Integer[] mPeakOrder = new Integer[0];

  private float mHeading;
  private float mCenterAngle;
  private float mFov = 50;
  private int mSelectedPeak = -1;
  @Nullable
  private Listener mListener;

  private final float mDensity;
  private final Paint mFill = new Paint();
  private final Paint mLine = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final Paint mText = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final Paint mHalo = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final Paint mSky = new Paint();
  private final Path mMarker = new Path();
  // The peaks drawn in the last frame with their screen positions, for taps.
  private final List<float[]> mDrawnPeaks = new ArrayList<>();

  private final GestureDetector mGestures;
  private final ScaleGestureDetector mScale;

  public PanoramaView(Context context, @Nullable AttributeSet attrs)
  {
    super(context, attrs);
    mDensity = getResources().getDisplayMetrics().density;
    mFill.setStyle(Paint.Style.FILL);
    mLine.setStyle(Paint.Style.STROKE);
    mLine.setStrokeCap(Paint.Cap.ROUND);
    mText.setTextSize(13 * mDensity);
    mText.setColor(0xFF1B1B1B);
    mHalo.set(mText);
    mHalo.setStyle(Paint.Style.STROKE);
    mHalo.setStrokeWidth(3 * mDensity);
    mHalo.setColor(0xCCFFFFFF);

    mGestures = new GestureDetector(context, new GestureDetector.SimpleOnGestureListener() {
      @Override
      public boolean onDown(@NonNull MotionEvent e)
      {
        return true;
      }

      @Override
      public boolean onScroll(@Nullable MotionEvent e1, @NonNull MotionEvent e2, float dx, float dy)
      {
        float scale = pxPerDegree();
        mHeading = normalize(mHeading + dx / scale);
        mCenterAngle -= dy / scale;
        mCenterAngle = Math.max(-60, Math.min(60, mCenterAngle));
        if (mListener != null)
          mListener.onUserTurned();
        invalidate();
        return true;
      }

      @Override
      public boolean onSingleTapUp(@NonNull MotionEvent e)
      {
        selectPeakAt(e.getX(), e.getY());
        return true;
      }
    });
    mScale = new ScaleGestureDetector(context, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
      @Override
      public boolean onScale(@NonNull ScaleGestureDetector detector)
      {
        mFov = Math.max(MIN_FOV, Math.min(MAX_FOV, mFov / detector.getScaleFactor()));
        invalidate();
        return true;
      }
    });
  }

  public void setListener(@Nullable Listener listener)
  {
    mListener = listener;
  }

  public void setPanorama(@NonNull Panorama data)
  {
    mData = data;
    int columns = data.getColumnCount();
    mEdgeAngles = new float[columns][];
    mEdgeDistances = new float[columns][];
    float maxTop = 0;
    for (int c = 0; c < columns; ++c)
    {
      int start = data.columnStarts[c];
      int end = data.columnStarts[c + 1];
      int count = 0;
      for (int i = start + 1; i < end; ++i)
        if (data.spanEdges[i])
          ++count;
      boolean hasTerrain = end > start;
      float[] angles = new float[count + (hasTerrain ? 1 : 0)];
      float[] distances = new float[angles.length];
      int k = 0;
      for (int i = start + 1; i < end; ++i)
      {
        if (!data.spanEdges[i])
          continue;
        angles[k] = data.spanAngles[i - 1];
        distances[k++] = data.spanDistances[i - 1];
      }
      if (hasTerrain)
      {
        angles[k] = data.spanAngles[end - 1];
        distances[k] = data.spanDistances[end - 1];
        maxTop = Math.max(maxTop, angles[k]);
      }
      mEdgeAngles[c] = angles;
      mEdgeDistances[c] = distances;
    }
    // The highest peaks first, then the nearer ones.
    mPeakOrder = new Integer[data.peakNames.length];
    for (int i = 0; i < mPeakOrder.length; ++i)
      mPeakOrder[i] = i;
    Arrays.sort(mPeakOrder, (a, b) -> {
      int byAltitude = Float.compare(data.peakAltitudes[b], data.peakAltitudes[a]);
      return byAltitude != 0 ? byAltitude : Float.compare(data.peakDistances[a], data.peakDistances[b]);
    });
    mCenterAngle = Math.min(20, maxTop / 2);
    mSelectedPeak = -1;
    invalidate();
  }

  public float getHeading()
  {
    return mHeading;
  }

  public void setHeading(float heading)
  {
    mHeading = normalize(heading);
    invalidate();
  }

  public void setSelectedPeak(int peak)
  {
    mSelectedPeak = peak;
    invalidate();
  }

  @Override
  public boolean onTouchEvent(MotionEvent event)
  {
    boolean handled = mScale.onTouchEvent(event);
    if (!mScale.isInProgress())
      handled |= mGestures.onTouchEvent(event);
    return handled || super.onTouchEvent(event);
  }

  @Override
  protected void onSizeChanged(int w, int h, int oldw, int oldh)
  {
    super.onSizeChanged(w, h, oldw, oldh);
    mSky.setShader(new LinearGradient(0, 0, 0, h, 0xFF7FAEDD, 0xFFEAF2FA, Shader.TileMode.CLAMP));
    // Narrower in portrait, so the mountains are not tiny.
    if (oldw == 0 || (w > h) != (oldw > oldh))
      mFov = w > h ? 70 : 40;
  }

  private float pxPerDegree()
  {
    return getWidth() / mFov;
  }

  private float y(float angle)
  {
    return getHeight() / 2f - (angle - mCenterAngle) * pxPerDegree();
  }

  private float x(float azimuth)
  {
    return getWidth() / 2f + wrap(azimuth - mHeading) * pxPerDegree();
  }

  @Override
  protected void onDraw(@NonNull Canvas canvas)
  {
    super.onDraw(canvas);
    canvas.drawRect(0, 0, getWidth(), getHeight(), mSky);
    mDrawnPeaks.clear();
    Panorama data = mData;
    if (data == null)
      return;

    float scale = pxPerDegree();
    float step = data.azimuthStep;
    int columns = data.getColumnCount();
    float halfWidth = step * scale / 2;
    int first = (int) Math.floor((mHeading - mFov / 2) / step) - 1;
    int last = (int) Math.ceil((mHeading + mFov / 2) / step) + 1;
    float bottom = getHeight();

    // The terrain from the bottom up, each piece colored by its distance.
    for (int k = first; k <= last; ++k)
    {
      int c = Math.floorMod(k, columns);
      float cx = getWidth() / 2f + (k * step - mHeading) * scale;
      float left = cx - halfWidth;
      float right = cx + halfWidth + 1;
      int start = data.columnStarts[c];
      int end = data.columnStarts[c + 1];
      if (start == end)
        continue;
      float below = y(data.bottoms[c]);
      mFill.setColor(NEAR);
      canvas.drawRect(left, below, right, bottom, mFill);
      for (int i = start; i < end; ++i)
      {
        float top = y(data.spanAngles[i]);
        if (top < below)
        {
          mFill.setColor(colorOf(data.spanDistances[i]));
          canvas.drawRect(left, top, right, below + 1, mFill);
        }
        below = top;
      }
    }

    // The ridge lines: an edge joins the most similar edge of the next column.
    float maxJump = Math.max(0.5f, 4 * mDensity / scale);
    for (int k = first; k < last; ++k)
    {
      int c = Math.floorMod(k, columns);
      int n = Math.floorMod(k + 1, columns);
      float x0 = getWidth() / 2f + (k * step - mHeading) * scale;
      float x1 = x0 + step * scale;
      float[] a0 = mEdgeAngles[c];
      float[] a1 = mEdgeAngles[n];
      for (int i = 0; i < a0.length; ++i)
      {
        boolean horizon = i == a0.length - 1;
        int match = -1;
        if (horizon && a1.length > 0)
          match = a1.length - 1;
        else
        {
          float best = maxJump;
          for (int j = 0; j < a1.length; ++j)
          {
            float d0 = mEdgeDistances[c][i];
            float d1 = mEdgeDistances[n][j];
            float jump = Math.abs(a1[j] - a0[i]);
            if (jump < best && Math.max(d0, d1) < 1.4f * Math.min(d0, d1))
            {
              best = jump;
              match = j;
            }
          }
        }
        if (match < 0)
          continue;
        float distance = mEdgeDistances[c][i];
        mLine.setStrokeWidth((horizon ? 2f : 1.2f) * mDensity);
        mLine.setColor(darker(colorOf(distance), horizon ? 0.35f : 0.55f));
        canvas.drawLine(x0, y(a0[i]), x1, y(a1[match]), mLine);
      }
    }

    drawPeaks(canvas, data);
    drawScale(canvas);
  }

  private void drawPeaks(@NonNull Canvas canvas, @NonNull Panorama data)
  {
    float labelWidth = mText.getTextSize() * 1.25f;
    float markerSize = 5 * mDensity;
    float gap = 26 * mDensity;
    List<Float> taken = new ArrayList<>();
    for (int peak : mPeakOrder)
    {
      float delta = wrap(data.peakAzimuths[peak] - mHeading);
      if (Math.abs(delta) > mFov / 2 + 1)
        continue;
      float px = x(data.peakAzimuths[peak]);
      boolean free = true;
      for (float t : taken)
      {
        if (Math.abs(t - px) < labelWidth)
        {
          free = false;
          break;
        }
      }
      if (!free && peak != mSelectedPeak)
        continue;
      taken.add(px);
      float py = y(data.peakAngles[peak]);
      boolean selected = peak == mSelectedPeak;
      int color = selected ? 0xFFD32F2F : 0xFF1B1B1B;

      mMarker.reset();
      mMarker.moveTo(px, py - markerSize);
      mMarker.lineTo(px - markerSize * 0.8f, py + markerSize * 0.4f);
      mMarker.lineTo(px + markerSize * 0.8f, py + markerSize * 0.4f);
      mMarker.close();
      mFill.setColor(color);
      canvas.drawPath(mMarker, mFill);
      mLine.setStrokeWidth(mDensity);
      mLine.setColor(color & 0x99FFFFFF);
      float base = py - gap;
      canvas.drawLine(px, py - markerSize, px, base, mLine);

      String label = data.peakNames[peak] + "  " + Math.round(data.peakAltitudes[peak]) + " m · "
                   + formatDistance(data.peakDistances[peak]);
      canvas.save();
      canvas.rotate(-90, px, base);
      float textY = base + mText.getTextSize() / 3;
      canvas.drawText(label, px, textY, mHalo);
      mText.setColor(color);
      mText.setFakeBoldText(selected);
      canvas.drawText(label, px, textY, mText);
      canvas.restore();
      mDrawnPeaks.add(new float[] {peak, px, py, base - mText.measureText(label)});
    }
  }

  // A compass scale along the top.
  private void drawScale(@NonNull Canvas canvas)
  {
    float scale = pxPerDegree();
    float band = 22 * mDensity;
    mFill.setColor(0x88FFFFFF);
    canvas.drawRect(0, 0, getWidth(), band, mFill);
    int tick = scale > 20 ? 1 : scale > 4 ? 5 : 15;
    int labelEvery = scale > 12 ? 10 : 45;
    mLine.setColor(0xFF37474F);
    mLine.setStrokeWidth(mDensity);
    mText.setColor(0xFF263238);
    mText.setFakeBoldText(false);
    float textSize = mText.getTextSize();
    mText.setTextSize(11 * mDensity);
    mText.setTextAlign(Paint.Align.CENTER);
    int from = (int) Math.floor((mHeading - mFov / 2) / tick) * tick;
    for (int d = from; d <= mHeading + mFov / 2 + tick; d += tick)
    {
      float px = getWidth() / 2f + (d - mHeading) * scale;
      int azimuth = Math.floorMod(d, 360);
      boolean labeled = azimuth % labelEvery == 0;
      canvas.drawLine(px, 0, px, labeled ? band * 0.35f : band * 0.2f, mLine);
      if (labeled)
      {
        String text = azimuth % 45 == 0 ? DIRECTIONS[azimuth / 45] : azimuth + "°";
        canvas.drawText(text, px, band * 0.9f, mText);
      }
    }
    // The view direction.
    mLine.setColor(0xFFD32F2F);
    mLine.setStrokeWidth(2 * mDensity);
    canvas.drawLine(getWidth() / 2f, 0, getWidth() / 2f, band * 0.5f, mLine);
    mText.setTextSize(textSize);
    mText.setTextAlign(Paint.Align.LEFT);
  }

  private void selectPeakAt(float tx, float ty)
  {
    float best = 28 * mDensity;
    int found = -1;
    for (float[] p : mDrawnPeaks)
    {
      // The marker, the leader line and the label above it.
      if (ty < p[3] - best || ty > p[2] + best)
        continue;
      float d = Math.abs(p[1] - tx);
      if (d < best)
      {
        best = d;
        found = (int) p[0];
      }
    }
    mSelectedPeak = found;
    invalidate();
    if (mListener != null)
      mListener.onPeakSelected(found);
  }

  /** The straight-line distance, e.g. "4.2 km" or "37 km". */
  @NonNull
  static String formatDistance(float meters)
  {
    float km = meters / 1000f;
    return String.format(Locale.getDefault(), km < 10 ? "%.1f km" : "%.0f km", km);
  }

  private static int colorOf(float distance)
  {
    double t = Math.log(Math.max(distance, NEAR_DISTANCE) / NEAR_DISTANCE) / Math.log(FAR_DISTANCE / NEAR_DISTANCE);
    t = Math.min(1, t);
    if (t < 0.5)
      return blend(NEAR, MIDDLE, (float) (t * 2));
    return blend(MIDDLE, FAR, (float) (t * 2 - 1));
  }

  private static int blend(int a, int b, float t)
  {
    return Color.rgb(Math.round(Color.red(a) + (Color.red(b) - Color.red(a)) * t),
                     Math.round(Color.green(a) + (Color.green(b) - Color.green(a)) * t),
                     Math.round(Color.blue(a) + (Color.blue(b) - Color.blue(a)) * t));
  }

  private static int darker(int color, float factor)
  {
    return Color.rgb(Math.round(Color.red(color) * factor), Math.round(Color.green(color) * factor),
                     Math.round(Color.blue(color) * factor));
  }

  static float normalize(float azimuth)
  {
    float a = azimuth % 360;
    return a < 0 ? a + 360 : a;
  }

  /** The difference of two azimuths in -180..180. */
  static float wrap(float delta)
  {
    float d = normalize(delta);
    return d >= 180 ? d - 360 : d;
  }
}
