package app.organicmaps.widget.placepage.sections;

import android.os.Bundle;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.fragment.app.Fragment;
import androidx.lifecycle.ViewModelProvider;
import app.organicmaps.R;
import app.organicmaps.sdk.maplayer.PoiNotes;
import app.organicmaps.util.UiUtils;
import app.organicmaps.widget.PoiNoteView;
import app.organicmaps.widget.placepage.PlacePageViewModel;

/** Maps&Fly: the own note and thumb of the selected map point, see PoiNotes. */
public class PlacePagePoiNoteFragment extends Fragment
{
  @Nullable
  @Override
  public View onCreateView(@NonNull LayoutInflater inflater, @Nullable ViewGroup container,
                           @Nullable Bundle savedInstanceState)
  {
    return inflater.inflate(R.layout.place_page_poi_note_fragment, container, false);
  }

  @Override
  public void onViewCreated(@NonNull View view, @Nullable Bundle savedInstanceState)
  {
    super.onViewCreated(view, savedInstanceState);
    final PoiNoteView noteView = (PoiNoteView) view;
    noteView.setListener(PoiNotes::setSelected);
    final PlacePageViewModel viewModel = new ViewModelProvider(requireActivity()).get(PlacePageViewModel.class);
    viewModel.getMapObject().observe(getViewLifecycleOwner(), mapObject -> {
      final PoiNotes.Note note = mapObject == null ? null : PoiNotes.getSelected();
      UiUtils.showIf(note != null, noteView);
      if (note != null)
        noteView.setNote(note);
    });
  }
}
