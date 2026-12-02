package app.organicmaps.widget;

import android.content.Context;
import android.content.res.ColorStateList;
import android.text.TextUtils;
import android.util.AttributeSet;
import android.view.LayoutInflater;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AlertDialog;
import androidx.core.content.ContextCompat;
import app.organicmaps.R;
import app.organicmaps.sdk.maplayer.PoiNotes;
import com.google.android.material.color.MaterialColors;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import java.util.function.Consumer;

/**
 * Maps&Fly: the own note of a map point with a thumb up and down, on the place page and the flight site sheet.
 * A tap on the set thumb takes it back, a tap on the text edits the note.
 */
public class PoiNoteView extends LinearLayout
{
  private final ImageView mThumbUp;
  private final ImageView mThumbDown;
  private final TextView mText;
  @NonNull
  private PoiNotes.Note mNote = new PoiNotes.Note("", PoiNotes.THUMB_NONE);
  @Nullable
  private Consumer<PoiNotes.Note> mListener;

  public PoiNoteView(@NonNull Context context)
  {
    this(context, null);
  }

  public PoiNoteView(@NonNull Context context, @Nullable AttributeSet attrs)
  {
    super(context, attrs);
    setOrientation(VERTICAL);
    LayoutInflater.from(context).inflate(R.layout.poi_note_view, this, true);
    mThumbUp = findViewById(R.id.poi_thumb_up);
    mThumbDown = findViewById(R.id.poi_thumb_down);
    mText = findViewById(R.id.poi_note_text);
    mThumbUp.setOnClickListener(v -> toggleThumb(PoiNotes.THUMB_UP));
    mThumbDown.setOnClickListener(v -> toggleThumb(PoiNotes.THUMB_DOWN));
    mText.setOnClickListener(v -> editText());
    refresh();
  }

  /** Called with each change of the note, which the listener saves. */
  public void setListener(@Nullable Consumer<PoiNotes.Note> listener)
  {
    mListener = listener;
  }

  public void setNote(@NonNull PoiNotes.Note note)
  {
    mNote = note;
    refresh();
  }

  private void toggleThumb(int thumb)
  {
    change(new PoiNotes.Note(mNote.mText, mNote.mThumb == thumb ? PoiNotes.THUMB_NONE : thumb));
  }

  private void editText()
  {
    final View view = LayoutInflater.from(getContext()).inflate(R.layout.poi_note_dialog, null);
    final EditText input = view.findViewById(R.id.poi_note_input);
    input.setText(mNote.mText);
    input.setSelection(input.getText().length());
    final MaterialAlertDialogBuilder builder =
        new MaterialAlertDialogBuilder(getContext(), R.style.MwmTheme_AlertDialog)
            .setTitle(R.string.poi_note_title)
            .setView(view)
            .setPositiveButton(
                R.string.save,
                (dialog, which) -> change(new PoiNotes.Note(input.getText().toString().trim(), mNote.mThumb)))
            .setNegativeButton(R.string.cancel, null);
    if (!mNote.mText.isEmpty())
      builder.setNeutralButton(R.string.delete, (dialog, which) -> change(new PoiNotes.Note("", mNote.mThumb)));
    final AlertDialog dialog = builder.create();
    // The keyboard opens right away, ready to write.
    final Window window = dialog.getWindow();
    if (window != null)
      window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
    input.requestFocus();
    dialog.show();
  }

  private void change(@NonNull PoiNotes.Note note)
  {
    mNote = note;
    refresh();
    if (mListener != null)
      mListener.accept(note);
  }

  private void refresh()
  {
    final int gray = MaterialColors.getColor(this, android.R.attr.textColorSecondary);
    final int up = ContextCompat.getColor(getContext(), R.color.poi_thumb_up);
    final int down = ContextCompat.getColor(getContext(), R.color.poi_thumb_down);
    mThumbUp.setImageTintList(ColorStateList.valueOf(mNote.mThumb == PoiNotes.THUMB_UP ? up : gray));
    mThumbDown.setImageTintList(ColorStateList.valueOf(mNote.mThumb == PoiNotes.THUMB_DOWN ? down : gray));
    mThumbUp.setSelected(mNote.mThumb == PoiNotes.THUMB_UP);
    mThumbDown.setSelected(mNote.mThumb == PoiNotes.THUMB_DOWN);
    if (TextUtils.isEmpty(mNote.mText))
    {
      mText.setText(R.string.poi_note_add);
      mText.setTextColor(gray);
    }
    else
    {
      mText.setText(mNote.mText);
      mText.setTextColor(MaterialColors.getColor(this, android.R.attr.textColorPrimary));
    }
  }
}
