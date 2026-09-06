// @file main.c
// @brief Main logic for Timer++
//
// Contains the higher level logic code
//
// @author Eric D. Phillips
// @date August 27, 2015
// @bugs No known bugs

#include "main.h"
#include "drawing.h"
#include "timer.h"
#include "utility.h"
#include <pebble.h>

// Main constants
#define BUTTON_HOLD_REPEAT_MS 100
#define SYSTEM_ENTRANCE_ANIMATION_MS 400
#ifdef PBL_TOUCH
// Distance a touch may move and still count as a tap
#define TOUCH_TAP_SLOP_PX 12
// Vertical drag distance per timer increment when scrubbing
#define TOUCH_DRAG_STEP_PX 16
#endif

// Main data structure
static struct {
  Window *window;           //< The base window for the application
  Layer *layer;             //< The base layer on which everything will be drawn
  ControlMode control_mode; //< The current control mode of the timer
  AppTimer *app_timer;      //< The AppTimer to keep the screen refreshing
} main_data;

// Function declarations
static void prv_app_timer_callback(void *data);

////////////////////////////////////////////////////////////////////////////////////////////////////
// Private Functions
//

// Rewind timer if button is clicked to stop vibration
static bool main_timer_rewind(void) {
  // check if timer is vibrating
  if (timer_is_vibrating()) {
    vibes_cancel();
    main_data.control_mode = ControlModeEditSec;
    timer_rewind();
    drawing_update();
    return true;
  }
  return false;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// Callbacks
//

// Get the current control mode of the timer
ControlMode main_get_control_mode(void) { return main_data.control_mode; }

// Background layer update procedure
static void prv_layer_update_proc_handler(Layer *layer, GContext *ctx) {
  // render the timer's visuals
  drawing_render(layer, ctx);
}

// Back click handler
static void prv_back_click_handler(ClickRecognizerRef recognizer, void *ctx) {
  // cancel vibrations
  main_timer_rewind();
  // get time parts
  uint16_t hr, min, sec;
  timer_get_time_parts(&hr, &min, &sec);
  // change control mode
  if ((hr && main_data.control_mode == ControlModeEditMin) ||
      main_data.control_mode == ControlModeEditSec) {
    main_data.control_mode--;
  } else {
    window_stack_pop(true);
  }
  // refresh
  drawing_update();
  layer_mark_dirty(main_data.layer);
}

// Increment the currently focused time field
static void prv_timer_increment_action(bool animate) {
  // increment timer
  int64_t increment;
  if (main_data.control_mode == ControlModeEditHr) {
    increment = MSEC_IN_HR;
  } else if (main_data.control_mode == ControlModeEditMin) {
    increment = MSEC_IN_MIN;
  } else {
    increment = MSEC_IN_SEC;
  }
  // get starting time components
  uint16_t o_hr, o_min, o_sec;
  timer_get_time_parts(&o_hr, &o_min, &o_sec);
  // increment timer
  timer_increment(increment);
  // compare final time parts and switch into edit hr mode
  uint16_t n_hr, n_min, n_sec;
  timer_get_time_parts(&n_hr, &n_min, &n_sec);
  if (o_min > n_min && !o_hr) {
    timer_increment(MSEC_IN_HR);
    main_data.control_mode = ControlModeEditHr;
  }
  // check if switched out of ControlModeEditHr
  if (timer_get_value_ms() / MSEC_IN_HR == 0 && main_data.control_mode == ControlModeEditHr) {
    main_data.control_mode = ControlModeEditMin;
  }
  // animate and refresh
  if (animate) {
    drawing_start_bounce_animation(true);
  }
  drawing_update();
  layer_mark_dirty(main_data.layer);
}

// Decrement the currently focused time field
static void prv_timer_decrement_action(bool animate) {
  // decrement timer
  int64_t increment;
  if (main_data.control_mode == ControlModeEditHr) {
    increment = -MSEC_IN_HR;
  } else if (main_data.control_mode == ControlModeEditMin) {
    increment = -MSEC_IN_MIN;
  } else {
    increment = -MSEC_IN_SEC;
  }
  timer_increment(increment);
  // check if switched out of ControlModeEditHr
  if (timer_get_value_ms() / MSEC_IN_HR == 0 && main_data.control_mode == ControlModeEditHr) {
    main_data.control_mode = ControlModeEditMin;
  }
  // animate and refresh
  if (animate) {
    drawing_start_bounce_animation(false);
  }
  drawing_update();
  layer_mark_dirty(main_data.layer);
}

// Up click handler
static void prv_up_click_handler(ClickRecognizerRef recognizer, void *ctx) {
  // rewind timer if clicked while timer is going off
  if (main_timer_rewind() || main_data.control_mode == ControlModeCounting) {
    return;
  }
  prv_timer_increment_action(!click_recognizer_is_repeating(recognizer));
}

// Select click handler
static void prv_select_click_handler(ClickRecognizerRef recognizer, void *ctx) {
  // rewind timer if clicked while timer is going off
  if (main_timer_rewind()) {
    return;
  }
  // change timer mode
  switch (main_data.control_mode) {
  case ControlModeEditHr:
    main_data.control_mode = ControlModeEditMin;
    break;
  case ControlModeEditMin:
    main_data.control_mode = ControlModeEditSec;
    break;
  case ControlModeEditSec:
    main_data.control_mode = ControlModeCounting;
    timer_toggle_play_pause();
    if (!main_data.app_timer) {
      prv_app_timer_callback(NULL);
    }
    break;
  case ControlModeCounting:
    main_data.control_mode = ControlModeEditSec;
    timer_toggle_play_pause();
    break;
  }
  // refresh
  drawing_update();
  layer_mark_dirty(main_data.layer);
}

// Select raw click handler
static void prv_select_raw_click_handler(ClickRecognizerRef recognizer, void *ctx) {
  // stop vibration
  vibes_cancel();
  // animate and refresh
  drawing_start_reset_animation();
  layer_mark_dirty(main_data.layer);
}

// Select long click handler
static void prv_select_long_click_handler(ClickRecognizerRef recognizer, void *ctx) {
  main_data.control_mode = ControlModeEditMin;
  timer_reset();
  // animate and refresh
  drawing_update();
  layer_mark_dirty(main_data.layer);
}

// Down click handler
static void prv_down_click_handler(ClickRecognizerRef recognizer, void *ctx) {
  // rewind timer if clicked while timer is going off
  if (main_timer_rewind() || main_data.control_mode == ControlModeCounting) {
    return;
  }
  prv_timer_decrement_action(!click_recognizer_is_repeating(recognizer));
}

// Click configuration provider
static void prv_click_config_provider(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_BACK, prv_back_click_handler);
  window_single_repeating_click_subscribe(BUTTON_ID_UP, BUTTON_HOLD_REPEAT_MS,
                                          prv_up_click_handler);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select_click_handler);
  window_raw_click_subscribe(BUTTON_ID_SELECT, prv_select_raw_click_handler, NULL, NULL);
  window_long_click_subscribe(BUTTON_ID_SELECT, BUTTON_HOLD_RESET_MS, prv_select_long_click_handler,
                              NULL);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, BUTTON_HOLD_REPEAT_MS,
                                          prv_down_click_handler);
}

#ifdef PBL_TOUCH
////////////////////////////////////////////////////////////////////////////////////////////////////
// Touch Input (Pebble Time 2)
//

// Touch data
static struct {
  GPoint start;               //< The position of the last touchdown
  int16_t last_step_y;        //< The y position at which the last drag step was applied
  bool dragging;              //< Whether the current gesture moved beyond the tap slop
  bool consumed;              //< Whether the current gesture has been fully handled
  AppTimer *long_press_timer; //< The AppTimer used to detect a long press
} touch_data;

// Whether touch input is currently ignored
static bool prv_touch_is_locked(void) {
  // the touchscreen is locked while the timer is running so a stray touch cannot pause it,
  // but a touch may still silence the alarm once the timer goes off
  return main_data.control_mode == ControlModeCounting && !timer_is_vibrating();
}

// Cancel any scheduled long press detection
static void prv_touch_cancel_long_press(void) {
  if (touch_data.long_press_timer) {
    app_timer_cancel(touch_data.long_press_timer);
    touch_data.long_press_timer = NULL;
  }
}

// Long press timer callback, mirrors holding the select button
static void prv_touch_long_press_callback(void *data) {
  touch_data.long_press_timer = NULL;
  touch_data.consumed = true;
  prv_select_long_click_handler(NULL, NULL);
}

// Handle a completed tap gesture
static void prv_touch_tap(GPoint point) {
  // check for taps directly on a time field
  const struct {
    uint8_t field;
    ControlMode mode;
  } field_modes[] = {{0, ControlModeEditHr}, {2, ControlModeEditMin}, {4, ControlModeEditSec}};
  for (uint8_t ii = 0; ii < ARRAY_LENGTH(field_modes); ii++) {
    GRect bounds = drawing_get_field_bounds(field_modes[ii].field);
    if (!grect_contains_point(&bounds, &point)) {
      continue;
    }
    if (main_data.control_mode == field_modes[ii].mode) {
      // tapping the focused field behaves like the select button
      prv_select_click_handler(NULL, NULL);
    } else {
      // tapping any other field focuses it for editing
      main_data.control_mode = field_modes[ii].mode;
      drawing_update();
      layer_mark_dirty(main_data.layer);
    }
    return;
  }
  // tapping above or below the time increments or decrements the focused field
  GRect sec_bounds = drawing_get_field_bounds(4);
  if (point.y < sec_bounds.origin.y) {
    prv_timer_increment_action(true);
  } else if (point.y >= sec_bounds.origin.y + sec_bounds.size.h) {
    prv_timer_decrement_action(true);
  }
}

// TouchService event handler
static void prv_touch_handler(const TouchEvent *event, void *context) {
  switch (event->type) {
  case TouchEvent_Touchdown:
    touch_data.start = GPoint(event->x, event->y);
    touch_data.last_step_y = event->y;
    touch_data.dragging = false;
    prv_touch_cancel_long_press();
    // ignore the gesture entirely while the timer is running
    if (prv_touch_is_locked()) {
      touch_data.consumed = true;
      break;
    }
    // touching the screen while the timer is going off rewinds it, like any button
    touch_data.consumed = main_timer_rewind();
    if (touch_data.consumed) {
      layer_mark_dirty(main_data.layer);
    } else {
      touch_data.long_press_timer =
          app_timer_register(BUTTON_HOLD_RESET_MS, prv_touch_long_press_callback, NULL);
    }
    break;
  case TouchEvent_PositionUpdate: {
    if (touch_data.consumed) {
      break;
    }
    if (!touch_data.dragging) {
      if (abs(event->x - touch_data.start.x) < TOUCH_TAP_SLOP_PX &&
          abs(event->y - touch_data.start.y) < TOUCH_TAP_SLOP_PX) {
        break;
      }
      touch_data.dragging = true;
      touch_data.last_step_y = event->y;
      prv_touch_cancel_long_press();
    }
    // vertical drags scrub the focused field while editing, dragging up increments
    int16_t steps = (touch_data.last_step_y - event->y) / TOUCH_DRAG_STEP_PX;
    if (steps) {
      for (int16_t ii = 0; ii < steps; ii++) {
        prv_timer_increment_action(false);
      }
      for (int16_t ii = 0; ii > steps; ii--) {
        prv_timer_decrement_action(false);
      }
      touch_data.last_step_y -= steps * TOUCH_DRAG_STEP_PX;
    }
    break;
  }
  case TouchEvent_Liftoff:
    prv_touch_cancel_long_press();
    if (!touch_data.consumed && !touch_data.dragging) {
      prv_touch_tap(touch_data.start);
    }
    break;
  }
}
#endif

// AppTimer callback
static void prv_app_timer_callback(void *data) {
  // check if timer is complete
  timer_check_elapsed();
  // refresh
  drawing_update();
  layer_mark_dirty(main_data.layer);
  // schedule next call
  main_data.app_timer = NULL;
  if (main_data.control_mode == ControlModeCounting) {
    uint32_t duration = timer_get_value_ms() % MSEC_IN_SEC;
    if (timer_is_chrono()) {
      duration = MSEC_IN_SEC - duration;
    }
    main_data.app_timer = app_timer_register(duration + 5, prv_app_timer_callback, NULL);
  }
}

// TickTimerService callback
static void prv_tick_timer_service_callback(struct tm *tick_time, TimeUnits units_changed) {
  // refresh
  layer_mark_dirty(main_data.layer);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// Loading and Unloading
//

// Initialize the program
static void prv_initialize(void) {
  // cancel any existing wakeup events
  wakeup_cancel_all();
  // load timer
  timer_persist_read();
  // set initial states
  if (timer_is_paused()) {
    // get time parts
    uint16_t hr, min, sec;
    timer_get_time_parts(&hr, &min, &sec);
    if (hr) {
      main_data.control_mode = ControlModeEditHr;
    } else {
      main_data.control_mode = ControlModeEditMin;
    }
  } else {
    main_data.control_mode = ControlModeCounting;
  }

  // initialize window
  main_data.window = window_create();
  ASSERT(main_data.window);
  window_set_click_config_provider(main_data.window, prv_click_config_provider);
  Layer *window_root = window_get_root_layer(main_data.window);
  GRect window_bounds = layer_get_bounds(window_root);
#ifdef PBL_SDK_2
  window_set_fullscreen(main_data.window, true);
  window_bounds.size.h = 168;
#endif
  window_stack_push(main_data.window, true);
  // initialize main layer
  main_data.layer = layer_create(window_bounds);
  ASSERT(main_data.layer);
  layer_set_update_proc(main_data.layer, prv_layer_update_proc_handler);
  layer_add_child(window_root, main_data.layer);

  // initialize drawing singleton
  drawing_initialize(main_data.layer);
  // subscribe to tick timer service
  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick_timer_service_callback);
#ifdef PBL_TOUCH
  // subscribe to touch service
  touch_service_subscribe(prv_touch_handler, NULL);
#endif
  // start refreshing
  AppLaunchReason reason = launch_reason();
  if (reason == APP_LAUNCH_QUICK_LAUNCH || reason == APP_LAUNCH_WAKEUP) {
    // launch timer immediately for wakeups and quick launches
    prv_app_timer_callback(NULL);
  } else {
    // the system opening animation freezes the app on the first frame, wait until that is done
    // before animating elements in (ideally there would be a better way to detect/get when the
    // system animation finished)
    app_timer_register(SYSTEM_ENTRANCE_ANIMATION_MS, prv_app_timer_callback, NULL);
  }
}

// Terminate the program
static void prv_terminate(void) {
#ifdef PBL_TOUCH
  // unsubscribe from touch service
  touch_service_unsubscribe();
#endif
  // unsubscribe from timer service
  tick_timer_service_unsubscribe();
  // schedule wakeup
  if (!timer_is_chrono() && !timer_is_paused()) {
    time_t wakeup_time = (epoch() + timer_get_value_ms()) / MSEC_IN_SEC;
    wakeup_schedule(wakeup_time, 0, true);
  }
  // destroy
  timer_persist_store();
  drawing_terminate();
  layer_destroy(main_data.layer);
  window_destroy(main_data.window);
}

// Entry point
int main(void) {
  prv_initialize();
  app_event_loop();
  prv_terminate();
}
