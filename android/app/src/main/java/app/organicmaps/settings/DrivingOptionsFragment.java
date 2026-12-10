package app.organicmaps.settings;

import android.os.Bundle;
import android.text.InputType;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.EditText;
import android.widget.RadioButton;
import android.widget.TextView;
import androidx.annotation.IdRes;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.annotation.StringRes;
import androidx.appcompat.widget.SwitchCompat;
import androidx.core.view.ViewCompat;
import app.organicmaps.MwmApplication;
import app.organicmaps.R;
import app.organicmaps.base.BaseMwmToolbarFragment;
import app.organicmaps.sdk.Router;
import app.organicmaps.sdk.routing.RoutingController;
import app.organicmaps.sdk.routing.RoutingOptions;
import app.organicmaps.sdk.settings.RoadType;
import app.organicmaps.util.UiUtils;
import app.organicmaps.util.WindowInsetUtils.PaddingInsetsListener;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.EnumMap;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Objects;
import java.util.Set;

public class DrivingOptionsFragment extends BaseMwmToolbarFragment
{
  private static final String BUNDLE_ROUTER = "router_type";
  private static final String BUNDLE_ROAD_TYPES = "road_type_ids";
  private static final String BUNDLE_ROUTE_OPTIMIZATION = "route_optimization";
  private static final String BUNDLE_CAR_SETTINGS = "car_settings";
  // Maps&Fly: the height to restore when clearances are switched on again.
  private static final String PREF_LAST_VEHICLE_HEIGHT = "LastVehicleHeightCm";
  private static final int MIN_VEHICLE_HEIGHT_CM = 100;
  private static final int MAX_VEHICLE_HEIGHT_CM = 499;
  private static final int DEFAULT_VEHICLE_HEIGHT_CM = 300;
  // Road types of every mode, as the route mode can change while this screen is open (e.g. by Android Auto).
  @NonNull
  private final Map<Router, Set<RoadType>> mRoadTypes = new EnumMap<>(Router.class);
  private boolean mOptimizationEnabledOnLoad;
  @NonNull
  private String mCarSettingsOnLoad = "";
  @NonNull
  private Router mRouter = Router.Vehicle;
  private View mContent;

  @Nullable
  @Override
  public View onCreateView(@NonNull LayoutInflater inflater, @Nullable ViewGroup container,
                           @Nullable Bundle savedInstanceState)
  {
    View root = inflater.inflate(R.layout.fragment_driving_options, container, false);
    mRouter = savedInstanceState != null ? Router.valueOf(savedInstanceState.getInt(BUNDLE_ROUTER)) : initialRouter();
    initViews(root);
    ViewCompat.setOnApplyWindowInsetsListener(mContent, new PaddingInsetsListener(false, true, true, true));
    for (Router router : Router.values())
    {
      final String key = roadTypesKey(router);
      mRoadTypes.put(router, savedInstanceState != null && savedInstanceState.containsKey(key)
                                 ? makeRouteTypes(savedInstanceState, key)
                                 : RoutingOptions.getActiveRoadTypes(router));
    }
    mOptimizationEnabledOnLoad = savedInstanceState != null ? savedInstanceState.getBoolean(BUNDLE_ROUTE_OPTIMIZATION)
                                                            : RoutingOptions.isRouteOptimizationEnabled();
    final String savedCarSettings =
        savedInstanceState != null ? savedInstanceState.getString(BUNDLE_CAR_SETTINGS) : null;
    mCarSettingsOnLoad = savedCarSettings != null ? savedCarSettings : carSettings();
    return root;
  }

  @NonNull
  private static Router initialRouter()
  {
    final Router router = RoutingController.get().getLastRouterType();
    // Only modes with avoid options have a tab.
    return router == Router.Pedestrian || router == Router.Bicycle ? router : Router.Vehicle;
  }

  @NonNull
  private static String roadTypesKey(@NonNull Router router)
  {
    return BUNDLE_ROAD_TYPES + "_" + router.name();
  }

  @NonNull
  private Set<RoadType> makeRouteTypes(@NonNull Bundle bundle, @NonNull String key)
  {
    Set<RoadType> result = new HashSet<>();
    List<Integer> items = Objects.requireNonNull(bundle.getIntegerArrayList(key));
    for (Integer each : items)
      result.add(RoadType.fromNativeValue(each));
    return result;
  }

  @Override
  public void onSaveInstanceState(@NonNull Bundle outState)
  {
    super.onSaveInstanceState(outState);
    outState.putInt(BUNDLE_ROUTER, mRouter.getType());
    for (Map.Entry<Router, Set<RoadType>> entry : mRoadTypes.entrySet())
    {
      ArrayList<Integer> savedRoadTypes = new ArrayList<>();
      for (RoadType each : entry.getValue())
        savedRoadTypes.add(each.nativeValue);
      outState.putIntegerArrayList(roadTypesKey(entry.getKey()), savedRoadTypes);
    }
    outState.putBoolean(BUNDLE_ROUTE_OPTIMIZATION, mOptimizationEnabledOnLoad);
    outState.putString(BUNDLE_CAR_SETTINGS, mCarSettingsOnLoad);
  }

  @NonNull
  private static String carSettings()
  {
    return RoutingOptions.getVehicleHeightCm() + "|" + RoutingOptions.getVignettes() + "|"
  + RoutingOptions.getMaxSpeedKmh() + "|" + RoutingOptions.getCurvyMaxSpeedKmh();
  }

  @Override
  public void onStop()
  {
    super.onStop();
    // A configuration change recreates the screen and reports nothing.
    if (requireActivity().isChangingConfigurations())
      return;

    final Router router = RoutingController.get().getLastRouterType();
    final boolean changed = !RoutingOptions.getActiveRoadTypes(router).equals(mRoadTypes.get(router))
                         || (router == Router.Vehicle && !carSettings().equals(mCarSettingsOnLoad));
    // A temporary switch to On must not reorder stops if the user switches back before leaving this screen.
    final boolean enabled = RoutingOptions.isRouteOptimizationEnabled();
    final boolean reordered = enabled && !mOptimizationEnabledOnLoad && RoutingController.get().optimizeRoutePoints();
    if (changed || reordered)
      RoutingController.get().onRoutingOptionsChanged();
    // Re-baseline so leaving this screen again (e.g. after Home) reports only what changed since.
    for (Router each : Router.values())
      mRoadTypes.put(each, RoutingOptions.getActiveRoadTypes(each));
    mOptimizationEnabledOnLoad = enabled;
    mCarSettingsOnLoad = carSettings();
  }

  private void initViews(@NonNull View root)
  {
    mContent = root.findViewById(R.id.content);

    SwitchCompat optimizationBtn = root.findViewById(R.id.route_optimization_btn);
    optimizationBtn.setChecked(RoutingOptions.isRouteOptimizationEnabled());
    optimizationBtn.setOnCheckedChangeListener(
        (buttonView, isChecked) -> RoutingOptions.setRouteOptimizationEnabled(isChecked));

    initRouterTab(root, R.id.vehicle, Router.Vehicle);
    initRouterTab(root, R.id.pedestrian, Router.Pedestrian);
    initRouterTab(root, R.id.bicycle, Router.Bicycle);
    bindOptions(root);
  }

  private void initRouterTab(@NonNull View root, @IdRes int buttonId, @NonNull Router router)
  {
    RadioButton button = root.findViewById(buttonId);
    button.setChecked(router == mRouter);
    button.setOnClickListener(v -> {
      mRouter = router;
      bindOptions(root);
    });
  }

  private void bindOptions(@NonNull View root)
  {
    bindOption(root, R.id.avoid_tolls_btn, RoadType.Toll);
    bindOption(root, R.id.avoid_motorways_btn, RoadType.Motorway);
    bindOption(root, R.id.avoid_ferries_btn, RoadType.Ferry);
    bindOption(root, R.id.avoid_dirty_roads_btn, RoadType.Dirty);
    bindOption(root, R.id.avoid_steps_btn, RoadType.Steps);
    bindOption(root, R.id.avoid_path_difficult_btn, RoadType.PathDifficult);
    bindOption(root, R.id.avoid_path_expert_btn, RoadType.PathExpert);
    bindOption(root, R.id.avoid_paved_btn, RoadType.Paved);
    bindCarOptions(root);
  }

  // Maps&Fly: vehicle height and bought vignettes of the car routing.
  private void bindCarOptions(@NonNull View root)
  {
    UiUtils.showIf(mRouter == Router.Vehicle, root.findViewById(R.id.car_options));
    if (mRouter != Router.Vehicle)
      return;

    SwitchCompat clearance = root.findViewById(R.id.avoid_low_clearance_btn);
    TextView height = root.findViewById(R.id.car_vehicle_height);
    clearance.setOnCheckedChangeListener(null);
    clearance.setChecked(RoutingOptions.getVehicleHeightCm() > 0);
    updateVehicleHeight(height);
    clearance.setOnCheckedChangeListener((unused, isChecked) -> {
      if (isChecked)
        RoutingOptions.setVehicleHeightCm(lastVehicleHeightCm());
      else
      {
        rememberVehicleHeight(RoutingOptions.getVehicleHeightCm());
        RoutingOptions.setVehicleHeightCm(0);
      }
      updateVehicleHeight(height);
    });
    height.setOnClickListener(v -> editVehicleHeight(clearance, height));

    TextView maxSpeed = root.findViewById(R.id.car_max_speed);
    TextView curvyMaxSpeed = root.findViewById(R.id.car_curvy_max_speed);
    updateSpeeds(maxSpeed, curvyMaxSpeed);
    maxSpeed.setOnClickListener(
        v -> editSpeed(R.string.car_max_speed_dialog, RoutingOptions.getMaxSpeedKmh(), speed -> {
          RoutingOptions.setMaxSpeedKmh(speed);
          updateSpeeds(maxSpeed, curvyMaxSpeed);
        }));
    curvyMaxSpeed.setOnClickListener(
        v -> editSpeed(R.string.car_curvy_max_speed_dialog, RoutingOptions.getCurvyMaxSpeedKmh(), speed -> {
          RoutingOptions.setCurvyMaxSpeedKmh(speed);
          updateSpeeds(maxSpeed, curvyMaxSpeed);
        }));

    TextView learned = root.findViewById(R.id.car_learned_drive_times);
    updateLearnedDriveTimes(learned);
    learned.setOnClickListener(
        v
        -> new MaterialAlertDialogBuilder(requireContext())
               .setTitle("Gelernte Fahrzeiten zurücksetzen?")
               .setMessage("Die Routen rechnen danach wieder mit den normalen Geschwindigkeiten.")
               .setPositiveButton("Zurücksetzen",
                                  (dlg, which) -> {
                                    RoutingOptions.resetLearnedDriveTimes();
                                    updateLearnedDriveTimes(learned);
                                  })
               .setNegativeButton(android.R.string.cancel, null)
               .show());

    bindVignettes(root.findViewById(R.id.vignettes));
  }

  // Maps&Fly: own driving times per road class, learned from followed car routes.
  private void updateLearnedDriveTimes(@NonNull TextView view)
  {
    final String[] names = {"Autobahn", "Land", "Stadt", "Kurvig"};
    final double[] data = RoutingOptions.getLearnedDriveTimes();
    final StringBuilder text = new StringBuilder("Gelernte Fahrzeiten (aus geführten Fahrten):");
    for (int i = 0; i < names.length && 2 * i + 1 < data.length; ++i)
    {
      final double factor = data[2 * i];
      final double minutes = data[2 * i + 1] / 60.0;
      text.append('\n').append(names[i]).append(": ");
      if (minutes < 1)
        text.append("noch keine Daten");
      else
        text.append(String.format(Locale.GERMANY, "%+d %% Zeit (%.0f min gefahren)", Math.round((factor - 1.0) * 100),
                                  minutes));
    }
    view.setText(text);
  }

  // Maps&Fly: the countries sorted by their name in the language of the phone.
  private void bindVignettes(@NonNull ViewGroup container)
  {
    container.removeAllViews();
    final List<String> codes = new ArrayList<>(List.of(RoutingOptions.getVignetteCountries()));
    codes.sort(Comparator.comparing(RoutingOptions::getVignetteCountryName));
    final LayoutInflater inflater = LayoutInflater.from(container.getContext());
    for (String code : codes)
    {
      SwitchCompat button = (SwitchCompat) inflater.inflate(R.layout.item_vignette_country, container, false);
      button.setText(RoutingOptions.getVignetteCountryName(code));
      bindVignette(button, code);
      container.addView(button);
    }
  }

  private void bindVignette(@NonNull SwitchCompat button, @NonNull String code)
  {
    button.setOnCheckedChangeListener(null);
    button.setChecked(RoutingOptions.getVignettes().contains(code));
    button.setOnCheckedChangeListener((unused, isChecked) -> {
      final Set<String> vignettes = RoutingOptions.getVignettes();
      if (isChecked)
        vignettes.add(code);
      else
        vignettes.remove(code);
      RoutingOptions.setVignettes(vignettes);
    });
  }

  private void updateSpeeds(@NonNull TextView maxSpeed, @NonNull TextView curvyMaxSpeed)
  {
    maxSpeed.setText(getString(R.string.car_max_speed, formatSpeed(RoutingOptions.getMaxSpeedKmh())));
    curvyMaxSpeed.setText(getString(R.string.car_curvy_max_speed, formatSpeed(RoutingOptions.getCurvyMaxSpeedKmh())));
  }

  @NonNull
  private String formatSpeed(int speedKmh)
  {
    return speedKmh > 0 ? speedKmh + " km/h" : getString(R.string.car_speed_unlimited);
  }

  private void editSpeed(@StringRes int titleId, int speedKmh, @NonNull java.util.function.IntConsumer onSet)
  {
    final EditText input = new EditText(requireContext());
    input.setInputType(InputType.TYPE_CLASS_NUMBER);
    input.setHint(R.string.car_speed_unlimited);
    if (speedKmh > 0)
      input.setText(String.valueOf(speedKmh));
    input.setSelectAllOnFocus(true);
    new MaterialAlertDialogBuilder(requireActivity(), R.style.MwmTheme_AlertDialog)
        .setTitle(titleId)
        .setView(input)
        .setPositiveButton(R.string.ok, (dialog, which) -> onSet.accept(parseSpeedKmh(input.getText().toString())))
        .setNegativeButton(R.string.cancel, null)
        .show();
  }

  // km/h; 0 (no limit) for an empty field or anything outside 30-200 km/h.
  static int parseSpeedKmh(@NonNull String text)
  {
    try
    {
      final int speed = Integer.parseInt(text.trim());
      return speed >= 30 && speed <= 200 ? speed : 0;
    }
    catch (NumberFormatException e)
    {
      return 0;
    }
  }

  private int lastVehicleHeightCm()
  {
    return MwmApplication.prefs(requireContext()).getInt(PREF_LAST_VEHICLE_HEIGHT, DEFAULT_VEHICLE_HEIGHT_CM);
  }

  private void rememberVehicleHeight(int heightCm)
  {
    if (heightCm > 0)
      MwmApplication.prefs(requireContext()).edit().putInt(PREF_LAST_VEHICLE_HEIGHT, heightCm).apply();
  }

  @NonNull
  private static String formatHeight(int heightCm)
  {
    return String.format(Locale.getDefault(), "%.2f", heightCm / 100.0);
  }

  private void updateVehicleHeight(@NonNull TextView height)
  {
    final int heightCm = RoutingOptions.getVehicleHeightCm();
    UiUtils.showIf(heightCm > 0, height);
    height.setText(getString(R.string.car_vehicle_height, formatHeight(heightCm) + " m"));
  }

  private void editVehicleHeight(@NonNull SwitchCompat clearance, @NonNull TextView height)
  {
    final EditText input = new EditText(requireContext());
    input.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL);
    input.setText(formatHeight(RoutingOptions.getVehicleHeightCm()));
    input.setSelectAllOnFocus(true);
    new MaterialAlertDialogBuilder(requireActivity(), R.style.MwmTheme_AlertDialog)
        .setTitle(R.string.car_vehicle_height_dialog)
        .setView(input)
        .setPositiveButton(R.string.ok,
                           (dialog, which) -> {
                             final int heightCm = parseHeightCm(input.getText().toString());
                             if (heightCm <= 0)
                               return;
                             RoutingOptions.setVehicleHeightCm(heightCm);
                             rememberVehicleHeight(heightCm);
                             clearance.setChecked(true);
                             updateVehicleHeight(height);
                           })
        .setNegativeButton(R.string.cancel, null)
        .show();
  }

  // Meters with a dot or comma, e.g. "2,9"; 0 for anything outside 1.00-4.99 m.
  static int parseHeightCm(@NonNull String text)
  {
    try
    {
      final int heightCm = (int) Math.round(Double.parseDouble(text.trim().replace(',', '.')) * 100);
      return heightCm >= MIN_VEHICLE_HEIGHT_CM && heightCm <= MAX_VEHICLE_HEIGHT_CM ? heightCm : 0;
    }
    catch (NumberFormatException e)
    {
      return 0;
    }
  }

  private void bindOption(@NonNull View root, @IdRes int buttonId, @NonNull RoadType roadType)
  {
    final Router router = mRouter;
    SwitchCompat button = root.findViewById(buttonId);
    UiUtils.showIf(RoutingOptions.supportsOption(router, roadType), (View) button.getParent());
    button.setOnCheckedChangeListener(null);
    button.setChecked(RoutingOptions.hasOption(router, roadType));
    // Another mode's settings are shown as they are, without animating the switches.
    button.jumpDrawablesToCurrentState();
    button.setOnCheckedChangeListener((unused, isChecked) -> {
      if (isChecked)
        RoutingOptions.addOption(router, roadType);
      else
        RoutingOptions.removeOption(router, roadType);
    });
  }
}
