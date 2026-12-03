package app.organicmaps.sdk.maplayer;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.annotation.UiThread;

/**
 * Maps&Fly: own notes and a thumb up or down on map points and paragliding sites. They are kept on the phone,
 * the points do not become bookmarks. On the map a point with a note gets a yellow rim, a thumb a badge.
 */
@UiThread
public final class PoiNotes
{
  public static final int THUMB_DOWN = -1;
  public static final int THUMB_NONE = 0;
  public static final int THUMB_UP = 1;

  public static final class Note
  {
    @NonNull
    public final String mText;
    public final int mThumb;

    public Note(@NonNull String text, int thumb)
    {
      mText = text;
      mThumb = thumb;
    }
  }

  private PoiNotes() {}

  /** The note of the selected map point, or null when the selection can not have one (e.g. a bookmark). */
  @Nullable
  public static Note getSelected()
  {
    final String text = nativeGetSelectedText();
    return text == null ? null : new Note(text, nativeGetSelectedThumb());
  }

  public static void setSelected(@NonNull Note note)
  {
    nativeSetSelected(note.mText, note.mThumb);
  }

  @NonNull
  public static Note getSite(@NonNull String siteId)
  {
    return new Note(nativeGetSiteText(siteId), nativeGetSiteThumb(siteId));
  }

  public static void setSite(@NonNull String siteId, double lat, double lon, @NonNull String name, @NonNull Note note)
  {
    nativeSetSite(siteId, lat, lon, name, note.mText, note.mThumb);
  }

  @Nullable
  private static native String nativeGetSelectedText();
  private static native int nativeGetSelectedThumb();
  private static native boolean nativeSetSelected(@NonNull String text, int thumb);
  @NonNull
  private static native String nativeGetSiteText(@NonNull String siteId);
  private static native int nativeGetSiteThumb(@NonNull String siteId);
  private static native void nativeSetSite(@NonNull String siteId, double lat, double lon, @NonNull String name,
                                           @NonNull String text, int thumb);
}
