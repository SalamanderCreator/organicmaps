package app.organicmaps.panorama;

import android.content.Context;
import android.content.Intent;
import androidx.annotation.NonNull;
import androidx.fragment.app.Fragment;
import app.organicmaps.R;
import app.organicmaps.base.BaseToolbarActivity;

/**
 * Maps&Fly: the mountain panorama of a place, see {@link PanoramaFragment}.
 */
public class PanoramaActivity extends BaseToolbarActivity
{
  private static final String EXTRA_TITLE = "title";

  public static void start(@NonNull Context context, double lat, double lon, @NonNull String title, boolean ownPosition)
  {
    context.startActivity(new Intent(context, PanoramaActivity.class)
                              .putExtra(PanoramaFragment.EXTRA_LAT, lat)
                              .putExtra(PanoramaFragment.EXTRA_LON, lon)
                              .putExtra(PanoramaFragment.EXTRA_OWN_POSITION, ownPosition)
                              .putExtra(EXTRA_TITLE, title));
  }

  @Override
  protected Class<? extends Fragment> getFragmentClass()
  {
    return PanoramaFragment.class;
  }

  @Override
  protected void onStart()
  {
    super.onStart();
    String title = getIntent().getStringExtra(EXTRA_TITLE);
    getToolbar().setTitle(title == null || title.isEmpty() ? getString(R.string.panorama)
                                                           : getString(R.string.panorama_of, title));
  }
}
