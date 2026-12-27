# What the firmware does

The SenseCAP MeshTracker X1 as a GPS logger: one fix a second kept on the device, read out as a USB drive of NMEA
files. The board is in [`../docs/hardware.md`](https://github.com/sigfridvonshrink/meshtracker-x1-logger/blob/main/docs/hardware.md), the code in [`firmware/`](https://github.com/sigfridvonshrink/meshtracker-x1-logger/blob/main/firmware/). The app's side is in [`app.md`](app.md).

## 1. What it is

```{needtable}
:tags: logger
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The X1 is a logger only
:id: RUL-logger_only
:status: ruled
:verify: none
:omit_reason: the purpose of the device, no single behaviour to test
:tags: logger
:aliases: XL-1

The X1 is a logger only.
:::

:::{rul} The LoRa chip is put to sleep at every start
:id: RUL-lora_chip_sleeps
:status: ruled
:verify: device
:tags: logger
:aliases: XL-1

The LoRa chip is put to sleep at every start.
:::

### The push window

```{needtable}
:tags: push_window
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Bluetooth is only for the phone's push
:id: RUL-bluetooth_only_for_push
:status: ruled
:verify: device
:tags: push_window
:aliases: XL-1

Bluetooth is only for the phone's push (`app.md`): orbit files, time and place, the morning start, the nag's leave, the
table and the charging curve to the X1; its state and its battery log to the phone ({need}`RUL-x1_sends_state`,
{need}`RUL-x1_sends_battery_log`).
:::

:::{rul} Bluetooth is on for 60 s from the cause, or from the last of the user's
:id: RUL-window_60_s_from_last_cause
:status: ruled
:verify: device
:tags: push_window
:aliases: XL-1

Bluetooth is on for 60 s from the cause that opens a push window, or from the last of the user's causes that come in it
({need}`RUL-user_cause_restarts_window`), and 30 s more for a pairing under way ({need}`RUL-pairing_has_30_s_more`); a push
ends it sooner.
:::

:::{rul} Outside a push window Bluetooth is off
:id: RUL-bluetooth_off_otherwise
:status: ruled
:verify: device
:tags: push_window
:aliases: XL-1

Outside a push window Bluetooth is off.
:::

:::{rul} A switch-on opens a push window
:id: RUL-window_at_switch_on
:status: ruled
:verify: device
:tags: push_window
:aliases: XL-1

Bluetooth is on for a push at a switch-on; not at a restart by the watchdog, which goes on logging
({need}`RUL-bluetooth_off_after_watchdog`).
:::

:::{rul} The morning start opens a push window
:id: RUL-window_at_morning_start
:status: ruled
:verify: device
:tags: push_window
:aliases: XL-1

Bluetooth is on for a push at the morning start, also when the X1 is already on ({need}`RUL-alarm_on_opens_window_only`).
:::

:::{rul} On the cable, the charge's asks open a push window
:id: RUL-window_at_charge_asks
:status: ruled
:verify: device
:tags: push_window
:aliases: XL-1

On the cable, Bluetooth is on for a push at the charge's asks ({need}`RUL-asks_before_a_noise`).
:::

:::{rul} While no push has come, each of the user's causes starts the 60 s again
:id: RUL-user_cause_restarts_window
:status: ruled
:verify: device
:tags: push_window
:aliases: XL-1

While no push has come, each of the user's causes — a switch-on, a double click, the morning start, the cable in
or out, a switch-off — starts the 60 s again.
:::

:::{rul} A pairing under way at the end of the 60 s has 30 s more
:id: RUL-pairing_has_30_s_more
:status: ruled
:verify: device
:tags: push_window
:aliases: XL-1

A pairing under way at the end of the 60 s has 30 s more.
:::

### The fix of each second

```{needtable}
:tags: fix_each_second
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} One fix a second
:id: RUL-fix_every_second
:status: ruled
:verify: required
:tags: fix_each_second
:aliases: XL-2

The X1 takes one fix a second.
:::

:::{rul} The fix is kept whether the X1 moves or stands still
:id: RUL-fix_kept_moving_or_still
:status: ruled
:verify: required
:tags: fix_each_second
:aliases: XL-2

Each second's fix is kept whether the X1 moves or stands still.
:::

:::{rul} The fixes use GPS, GLONASS, Galileo and BeiDou
:id: RUL-four_satellite_systems
:status: ruled
:verify: required
:tags: fix_each_second
:aliases: XL-2

The fixes use GPS, GLONASS, Galileo and BeiDou.
:::

:::{rul} Beside each fix, the barometer's pressure of that second, always, alone
:id: RUL-pressure_of_that_second
:status: ruled
:verify: required
:tags: fix_each_second
:aliases: XL-2b

Beside each fix, the **barometer's** pressure of that second, always, alone: its line is always written, with 9999.9999
when the barometer gave no reading that second ({need}`RUL-nmea_pressure_none`).
:::

:::{rul} The barometer gives one reading a second
:id: RUL-barometer_once_a_second
:status: ruled
:verify: required
:tags: fix_each_second
:aliases: XL-2b

The barometer's pressure is one reading a second.
:::

:::{rul} The barometer is read at its standard setting
:id: RUL-barometer_standard_setting
:status: ruled
:verify: required
:tags: fix_each_second
:aliases: XL-2b

The barometer is read at its standard setting: the pressure 16 times oversampled.
:::

:::{rul} The pressure is compensated with that second's own temperature
:id: RUL-pressure_compensated
:status: ruled
:verify: device
:tags: fix_each_second
:aliases: XL-2b

The pressure is compensated with that second's own temperature before it is stored.
:::

:::{rul} The temperature and the battery's voltage are not in the track
:id: RUL-temperature_voltage_not_in_track
:status: ruled
:verify: required
:tags: fix_each_second
:aliases: XL-2b

The temperature and the battery's voltage are in the battery log ({need}`RUL-log_of_the_cells_life`), not in the track.
:::

:::{rul} The receiver's holding of the position at low speed is off
:id: RUL-low_speed_hold_off
:status: ruled
:verify: required
:tags: fix_each_second
:aliases: XL-2a

The track is **raw**: the receiver's holding of the position at low speed is off (`$PAIR070,0`).
:::

:::{rul} The logger smooths, thins and drops nothing
:id: RUL-logger_drops_nothing
:status: ruled
:verify: required
:tags: fix_each_second
:aliases: XL-2a

The track is **raw**: the logger smooths, thins and drops nothing: that is left to whatever reads the track. Only a fix of
the same second as the last one kept, or up to 4 s before it, is left out, within one day: across midnight it goes into the new
day's file.
:::

:::{rul} The elevation mask stays the receiver's own, 5°
:id: RUL-elevation_mask
:status: ruled
:verify: device
:tags: fix_each_second
:aliases: XL-2c

The elevation mask stays the receiver's own, **5°**.
:::

## 2. The button

```{needtable}
:tags: button
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Off, the button held 3 s switches the X1 on
:id: RUL-hold_switches_on
:status: ruled
:verify: device
:tags: button

Off, the button held 3 s switches the X1 on.
:::

:::{rul} The 3 s count from the controller's start
:id: RUL-hold_counts_from_start
:status: ruled
:verify: device
:tags: button

Off, the 3 s of the hold count from the controller's start.
:::

:::{rul} On, the button held 3 s closes the file and switches the X1 off
:id: RUL-hold_switches_off
:status: ruled
:verify: device
:tags: button

On, the button held 3 s closes the file and switches the X1 off.
:::

:::{rul} A short press shows the charge once
:id: RUL-short_press_shows_charge
:status: ruled
:verify: device
:tags: button

A short press shows the charge once ({need}`RUL-charge_as_slow_pulses`), the X1 off or on; on, the state's light comes after it.
:::

:::{rul} A short press shows the charge also while a push window only waits
:id: RUL-short_press_in_waiting_window
:status: ruled
:verify: device
:tags: button
:aliases: XL-27

While a push window only waits for the phone, a short press shows the charge once in the place of the window's light ({need}`RUL-push_light_waiting`).
:::

:::{rul} A double click opens a push window
:id: RUL-double_click_opens_window
:status: ruled
:verify: device
:tags: button

A double click opens a push window: on, always; off, on the cable.
:::

:::{rul} Off and unplugged, a double click opens no window
:id: RUL-double_click_off_unplugged
:status: ruled
:verify: device
:tags: button

Off and unplugged, a double click opens no window: it shows the charge once, as a short press does.
:::

:::{rul} The button held while the cable goes in brings the bootloader's drive
:id: RUL-button_held_at_plug
:status: ruled
:verify: device
:tags: button

The button held while the cable goes in brings the bootloader's drive, the X1 off or on; held at that moment is enough.
:::

:::{rul} On, the file is closed before the bootloader's drive
:id: RUL-bootloader_closes_file_first
:status: ruled
:verify: device
:tags: button

On, the file is closed before the bootloader's drive comes.
:::

:::{rul} Below 3.3 V and unplugged the X1 does not switch on
:id: RUL-too_empty_stays_off
:status: ruled
:verify: device
:tags: button
:aliases: XL-4

Below 3.3 V and unplugged the X1 does not switch on.
:::

:::{rul} Below 3.3 V and unplugged, a logging X1 switches off
:id: RUL-empty_switches_off
:status: ruled
:verify: device
:tags: button
:aliases: XL-4

Below 3.3 V and unplugged while logging, the X1 closes the file and switches off as the button does.
:::

:::{rul} The cable switches nothing on or off
:id: RUL-cable_switches_nothing
:status: ruled
:verify: device
:tags: button
:aliases: XL-4

Plugging in or unplugging switches nothing on or off.
:::

## 3. The light and the vibrations

```{needtable}
:tags: light
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} No state rests on colour alone
:id: RUL-no_state_rests_on_colour
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Every state has its own count or pace, so none rests on colour alone: the lights can be read without telling the
colours apart.
:::

:::{rul} Each shape has one subject
:id: RUL-each_shape_one_subject
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Each shape has one subject: slow pulses are the charge; short blinks, counted, the precision; one long flash,
searching; steady is full; flashing without pause wants the user now (the write error, the nag); a
blink every second is Bluetooth ({need}`RUL-push_light_waiting`); dark is off.
:::

:::{rul} The light shows the first state that applies
:id: RUL-first_state_that_applies
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

The light shows one state, the first of these that applies: the log cannot be written; battery low; searching; logging, best accuracy;
logging; off, charging, past 80 %; off, full; off, charging; off, unplugged.
:::

:::{rul} The log cannot be written: red without pause, and a beep each second
:id: RUL-light_write_error
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

While the log cannot be written: red, flashing without pause; a beep each second.
:::

:::{rul} Only the write error takes the place of everything
:id: RUL-write_error_replaces_all
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Among the states only the write error takes the place of everything: battery low takes no turns with it. A push window's light
({need}`RUL-push_light_replaces`) and the charge asked for by a short press ({need}`RUL-short_press_shows_charge`) still show ahead of it.
:::

:::{rul} A write error shows for at least 10 s
:id: RUL-write_error_shows_10_s
:status: ruled
:verify: device
:tags: light
:aliases: XL-5

A write error shows for at least 10 s.
:::

:::{rul} Battery low: red, one slow pulse
:id: RUL-light_battery_low
:status: ruled
:verify: device
:tags: light
:aliases: XL-5

Battery low — below 10 %, until 13 % again: red, one slow pulse, the charge's shape.
:::

:::{rul} Battery low takes turns with the state's own light
:id: RUL-battery_low_takes_turns
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Battery low takes turns: below 10 % one group of flashes is the state's — searching, logging, best accuracy — the
next battery low's, and so on, the state's first, so that the last hours still tell whether there is a fix.
:::

:::{con} Battery low taking turns, each group is seen half as often
:id: CON-battery_low_turns_pace
:status: ruled
:tags: light
:follows_from: RUL-battery_low_takes_turns, RUL-flashes_repeat

With battery low taking turns, each group of flashes, the state's and battery low's, is seen every 20 s on battery, every 6 s on the cable.
:::

:::{rul} Searching: green, one long flash
:id: RUL-light_searching
:status: ruled
:verify: device
:tags: light
:aliases: XL-5

Searching — no fix for 3.5 s: green, one long flash, on the cable too.
:::

:::{rul} Logging, best accuracy: blue, two flashes
:id: RUL-light_logging_best
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Logging, best accuracy ({need}`RUL-best_accuracy_limit`): blue, two flashes.
:::

:::{rul} Logging: green, one flash
:id: RUL-light_logging
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Logging: green, one flash.
:::

:::{rul} Off, charging, past 80 %: red, flashing fast, unless full with the nag off
:id: RUL-light_off_past_80
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Off, charging, past 80 %: red, flashing fast, the nag ({need}`RUL-nag_light_always`), unless full with the nag off
({need}`RUL-full_green_with_nag_off`).
:::

:::{rul} Off, full: green, steady
:id: RUL-light_off_full
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Off, full: green, steady; nothing else is steady.
:::

:::{rul} Off, charging: red, slow pulses
:id: RUL-light_off_charging
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Off, charging: red, slow pulses, the charge ({need}`RUL-charge_as_slow_pulses`).
:::

:::{rul} Off, unplugged: dark
:id: RUL-light_off_unplugged
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

Off, unplugged: dark.
:::

:::{rul} The flashes repeat every 10 s on battery, every 3 s plugged in
:id: RUL-flashes_repeat
:status: ruled
:verify: required
:tags: light
:aliases: XL-5

The flashes repeat every 10 s on battery, every 3 s plugged in.
:::

:::{con} Plugged in while logging, the light shows the logging
:id: CON-plugged_logging_shows_logging
:status: ruled
:tags: light
:aliases: XL-5
:follows_from: RUL-first_state_that_applies

Plugged in while logging, the light shows the logging.
:::

:::{rul} A page lost at the switch-off has no sign
:id: RUL-lost_page_no_sign
:status: ruled
:verify: none
:omit_reason: something not done: the close's result is left unused at the switch-off (main.cpp:1036), and only a failing flash would bring it about
:tags: light
:aliases: XL-5

A page lost at the switch-off has no sign (nothing can be done about it then).
:::

### The vibrations

```{needtable}
:tags: vibration
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The X1 vibrates only at power events
:id: RUL-vibrates_only_at_power_events
:status: ruled
:verify: device
:tags: vibration
:aliases: XL-5, XL-27

The X1 vibrates only at power events. Nothing else vibrates: no short press, not the nag, not a push — the X1 is then in the hand, just
switched on or double-clicked.
:::

:::{rul} One long vibration: switched on
:id: RUL-vibration_switched_on
:status: ruled
:verify: device
:tags: vibration
:aliases: XL-5

One long vibration: switched on, by the hold or the morning start.
:::

:::{rul} Two short vibrations: switching off
:id: RUL-vibration_switching_off
:status: ruled
:verify: device
:tags: vibration
:aliases: XL-5

Two short vibrations: switching off, by the hold — at the 3 s mark, before the file is closed — or below 3.3 V.
:::

:::{rul} Three short vibrations: too empty to switch on
:id: RUL-vibration_too_empty
:status: ruled
:verify: device
:tags: vibration
:aliases: XL-5

Three short vibrations: too empty to switch on ({need}`RUL-too_empty_stays_off`).
:::

### The light of a push

```{needtable}
:tags: push_light
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} While Bluetooth is on for a push, its own light replaces the state's
:id: RUL-push_light_replaces
:status: ruled
:verify: device
:tags: push_light
:aliases: XL-27

While Bluetooth is on for the phone's push, its own light replaces the state's, except in the windows of the charge's asks and of
full ({need}`RUL-ask_keeps_charge_light`).
:::

:::{rul} Waiting for the phone: one short white flash every second
:id: RUL-push_light_waiting
:status: ruled
:verify: device
:tags: push_light
:aliases: XL-27

Waiting for the phone: one short white flash every second, in a switch-off's window **two**.
:::

:::{rul} No phone within the 60 s is no error
:id: RUL-no_phone_no_error
:status: ruled
:verify: device
:tags: push_light
:aliases: XL-27

No phone within the 60 s is no error: the pattern simply stops.
:::

:::{rul} While the push comes in: blue and green in turn, fast
:id: RUL-push_light_coming_in
:status: ruled
:verify: required
:tags: push_light
:aliases: XL-27

While the push comes in: blue and green in turn, fast, about four times a second.
:::

:::{rul} A push that went well has no sign
:id: RUL-good_push_no_sign
:status: ruled
:verify: device
:tags: push_light
:aliases: XL-27

Bluetooth off, the pattern simply stops and the state's light comes back: a push that went well needs no sign.
:::

:::{rul} A push with errors ends with red blinking for 3 s
:id: RUL-push_with_errors_red
:status: ruled
:verify: required
:tags: push_light
:aliases: XL-27

A push with errors (a file refused, the link lost before the end) ends with **red blinking for 3 s**, at the push's pace, then the
state's light.
:::

:::{rul} A failed push's red light is shown out before the deepest sleep
:id: RUL-error_light_before_sleep
:status: ruled
:verify: device
:tags: push_light

The 3 s of red after a push with errors are shown out before the X1 goes to its deepest sleep — after a switch-off's window
too, unplugged — and before the light of a window that follows at once.
:::

### Best accuracy

```{needtable}
:tags: accuracy
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Best accuracy: the receiver's error estimate at or below 2.5 m
:id: RUL-best_accuracy_limit
:status: ruled
:verify: device
:tags: accuracy
:aliases: XL-6

"Best accuracy" is the receiver's own error estimate (`GST`, the semi-major axis) at or below **2.5 m**, a good fix under
open sky.
:::

🔑 The estimate is a standard deviation, a ± around the fix along its worst direction: not a diameter, and not a circle that holds every fix.

:::{rul} A flash is blue when more than half of the fixes since the last were that good
:id: RUL-blue_when_most_fixes_best
:status: ruled
:verify: required
:tags: accuracy
:aliases: XL-6

Each flash tells of the fixes since the flash before: **blue when more than half of them** were that good, otherwise green.
:::

:::{con} Without GST the light is never blue
:id: CON-no_gst_never_blue
:status: ruled
:tags: accuracy
:aliases: XL-6
:follows_from: RUL-best_accuracy_limit, RUL-blue_when_most_fixes_best

Without `GST` it is never blue.
:::

:::{rul} A group of flashes is never a mixture
:id: RUL-group_never_mixed
:status: ruled
:verify: required
:tags: accuracy
:aliases: XL-6

A group is one green flash or two blue ones, never a mixture.
:::

## 4. The battery

```{needtable}
:tags: battery
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Off the cable the charge is read from the voltage, by the table in use
:id: RUL-charge_read_from_voltage
:status: ruled
:verify: device
:tags: battery
:aliases: XL-7

Off the cable the charge is read from the voltage, by **the table in use**, from the first reading after an unplugging on
({need}`RUL-charge_until_first_reading`); on the cable it is not ({need}`RUL-charge_on_the_cable`).
:::

:::{rul} The table in use has a percent every 10 mV, from 3.30 V up to 100 %
:id: RUL-table_percent_every_10_mv
:status: ruled
:verify: required
:tags: battery
:aliases: XL-7

The table in use has a percent every 10 mV, from 3.30 V — the switch-off ({need}`RUL-empty_switches_off`), 0 % — up to 100 %.
:::

:::{rul} Above the table's last step the charge is 100 %
:id: RUL-charge_above_table
:status: ruled
:verify: required
:tags: battery
:aliases: XL-7

Above the last step of the table in use, the charge is 100 %.
:::

:::{rul} The table in use is the one the app sent last
:id: RUL-table_the_app_sent_last
:status: ruled
:verify: device
:tags: battery
:aliases: XL-7, XL-40

The table in use is the one the app sent last ({need}`RUL-table_checked_for_damage`): the X1 uses the table it is given
({need}`RUL-app_table_own_when_used`).
:::

:::{rul} Without a good table from the app, a new X1's is in use
:id: RUL-table_of_a_new_x1
:status: ruled
:verify: required
:tags: battery
:aliases: XL-7

Until a table came from the app, or if the stored one does not pass its check, the table in use is **a new X1's**, one
run from full to the switch-off, measured: `reference/logging_curve.csv`.
:::

:::{rul} On the cable the charge is the X1's place on the charging curve
:id: RUL-charge_on_the_cable
:status: ruled
:verify: required
:tags: battery
:aliases: XL-7

**On the cable the charge is the X1's place on the charging curve** ({need}`RUL-curve_empty_to_done`), not read from the
voltage by the table in use — the charger lifts it.
:::

:::{rul} After an unplugging the charge is the curve's last until a reading
:id: RUL-charge_until_first_reading
:status: ruled
:verify: device
:tags: battery
:aliases: XL-7

From an unplugging until the first reading off the cable the charge is the curve's last.
:::

:::{rul} The charge as slow pulses, in groups of 1 to 5
:id: RUL-charge_as_slow_pulses
:status: ruled
:verify: required
:tags: battery
:aliases: XL-8

The charge as slow pulses, in groups: 1 below 20 %, 2 from 20 %, 3 from 40 %, **4 from 60 %**, 5 from 80 %.
:::

### The nag past 80 %

```{needtable}
:tags: nag
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Charging with the logger off, past 80 % it nags until the unplugging
:id: RUL-nag_until_unplugging
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

Charging with the logger off, past 80 % it nags until the unplugging (the battery kept between 20 and 80 %)
({need}`RUL-full_green_with_nag_off`).
:::

:::{rul} The nag's light is red, flashing fast, always but full with the nag off
:id: RUL-nag_light_always
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

While it nags the light is **red, flashing fast, always** — to be reminded it goes over, with the nag off too — except full with
the nag off ({need}`RUL-full_green_with_nag_off`).
:::

:::{rul} The nag beeps only with the phone's leave
:id: RUL-nag_beeps_with_leave
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

The nag beeps **only with the phone's leave** ({need}`RUL-answer_is_the_leave`, {need}`RUL-no_phone_is_leave`).
:::

:::{rul} Past 80 % the nag is two beeps every minute
:id: RUL-nag_two_beeps
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

Past 80 % the nag sounds two beeps every minute.
:::

:::{rul} Past 85 % the nag is five beeps every 10 s
:id: RUL-nag_five_beeps
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

Past 85 % the nag sounds five beeps every 10 s.
:::

:::{con} The nag does not vibrate
:id: CON-nag_no_vibration
:status: ruled
:tags: nag
:aliases: XL-9
:follows_from: RUL-vibrates_only_at_power_events

The nag has no vibration ({need}`RUL-vibrates_only_at_power_events`).
:::

:::{con} The nag has no beep before 80 %
:id: CON-no_beep_before_80
:status: ruled
:tags: nag
:aliases: XL-9
:follows_from: RUL-nag_until_unplugging, RUL-nag_two_beeps

The nag has no beep before 80 %.
:::

:::{rul} The nag's marks are the charge as counted on the cable
:id: RUL-nag_marks_counted_charge
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

The nag's marks are the charge as counted on the cable ({need}`RUL-charge_on_the_cable`).
:::

:::{rul} The nag's marks are passed only upward
:id: RUL-nag_marks_only_upward
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

The nag's marks count only upward ({need}`RUL-nag_marks_begin_again`).
:::

:::{rul} The nag's marks do not count in the first minute
:id: RUL-nag_marks_not_first_minute
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

The nag's marks do not count in the first minute.
:::

:::{con} Full with the nag on, the nag's light stays red and fast
:id: CON-nag_full_stays_red
:status: ruled
:tags: nag
:aliases: XL-9
:follows_from: RUL-nag_light_always, RUL-full_green_with_nag_off

Full with the nag on, the light stays red and fast ({need}`RUL-full_green_with_nag_off`).
:::

:::{rul} Full, the first minute aside, the light is green steady only with the nag off
:id: RUL-full_green_with_nag_off
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

Full, the first minute aside ({need}`RUL-nag_marks_not_first_minute`), the light is green steady only with the nag off.
:::

:::{rul} Full counts from the first time it is seen to the unplugging
:id: RUL-full_holds_to_unplugging
:status: ruled
:verify: required
:tags: nag
:aliases: XL-9

Full counts from the first time it is seen, the first minute aside, to the unplugging: the charger topping up, or the
cell settling lower, does not end it.
:::

Unplugging is the user's: no known pin stops the charger.

:::{rul} The nag's beeps hold nothing up
:id: RUL-beeps_hold_nothing_up
:status: ruled
:verify: device
:tags: nag
:aliases: XL-9

The beeps hold nothing up: a click among them is taken.
:::

:::{rul} A switch-on or the unplugging ends the beeps at once
:id: RUL-beeps_end_at_once
:status: ruled
:verify: device
:tags: nag
:aliases: XL-9

A switch-on or the unplugging ends the beeps at once.
:::

### The charge's windows and the phone's leave

```{needtable}
:tags: charge_window
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The charge asks the phone before it makes a noise
:id: RUL-asks_before_a_noise
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

The charge asks the phone before it makes a noise.
:::

:::{rul} The charge's first ask: a push window as it passes 80 %
:id: RUL-ask_at_80
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

On the cable, the logger off, the X1 opens a push window ({need}`RUL-window_at_charge_asks`) as the charge passes 80 %;
when it is past it already, after the first minute ({need}`RUL-nag_marks_not_first_minute`) or at the switch-off.
:::

:::{rul} Past 80 % the charge asks again every 10 min
:id: RUL-ask_every_10_min
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

On the cable, the logger off, the X1 opens a push window every 10 min after the one at 80 %, while the charge is past it.
:::

:::{rul} The phone's answer is the leave: noise unless in Do Not Disturb
:id: RUL-answer_is_the_leave
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

The phone's answer, at any push on the cable, is the leave: noise allowed unless the phone is in Do Not Disturb (`app.md`
{need}`RUL-msg_01_leave_noise`).
:::

:::{rul} The leave also tells whether the app's nag is unticked
:id: RUL-leave_tells_nag_unticked
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

The leave also tells whether the app's "Charge: nag when over 80 %" is unticked (`app.md` {need}`RUL-msg_01_leave_nag_off`).
:::

:::{rul} No phone in the window of a charge's ask is leave
:id: RUL-no_phone_is_leave
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

**No phone in the window of a charge's ask is leave**: it nags, unless the nag is off ({need}`RUL-nag_off_to_unplugging`) —
whatever other cause the window took before a push.
:::

:::{rul} Until an answer, the leave in force goes on
:id: RUL-in_force_until_answer
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

Until an answer, or an ask's window with no phone ({need}`RUL-no_phone_is_leave`), the leave in force goes on; no beeps
begin while a push window is open.
:::

:::{rul} The nag's beeps start when the 80 % window ends
:id: RUL-nag_starts_after_window
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

The nag's beeps start when the 80 % window ends; its light starts at 80 % ({need}`RUL-nag_light_always`).
:::

:::{rul} The windows of the charge's asks and of full keep the charge's light
:id: RUL-ask_keeps_charge_light
:status: ruled
:verify: device
:tags: charge_window
:aliases: XL-37

The windows of the charge's asks and of full ({need}`RUL-full_opens_window`) keep the charge's light, not a push's ({need}`RUL-push_light_replaces`): the X1 is not in
the hand — unless a user's cause is among theirs.
:::

:::{rul} The cable going in opens a window
:id: RUL-cable_in_opens_window
:status: ruled
:verify: device
:tags: charge_window
:aliases: XL-37

The cable going in opens a window too, logging or not.
:::

:::{rul} The cable going out opens a window
:id: RUL-cable_out_opens_window
:status: ruled
:verify: device
:tags: charge_window
:aliases: XL-37

The cable going out opens a window too, logging or not.
:::

:::{con} The cable's windows have a push's light
:id: CON-cable_windows_push_light
:status: ruled
:tags: charge_window
:aliases: XL-37
:follows_from: RUL-push_light_replaces, RUL-ask_keeps_charge_light, RUL-cable_in_opens_window, RUL-cable_out_opens_window

The windows of the cable going in and going out have a push's light ({need}`RUL-push_light_waiting`).
:::

:::{rul} At the plug the X1 tells the charge before it
:id: RUL-plug_tells_charge_before
:status: ruled
:verify: device
:tags: charge_window
:aliases: XL-37

At the plug the X1 tells the charge before it ({need}`RUL-before_plug_first_that_applies`).
:::

:::{rul} At the unplugging's push the X1 tells the charge's result as counted
:id: RUL-unplugging_tells_result
:status: ruled
:verify: device
:tags: charge_window
:aliases: XL-37, XL-38

At the unplugging's push the X1 tells the charge's result, the last charge ({need}`RUL-last_charge_fields`), as counted.
:::

:::{rul} Full on the cable opens a window, once a charge
:id: RUL-full_opens_window
:status: ruled
:verify: device
:tags: charge_window
:aliases: XL-37

**Full** on the cable, logging or not, opens a window too, once a charge, not in the first minute on the cable
(so plugged in already full, a minute after the plug) and when no other window is open: the app hears of the end of the
charging before the unplugging.
:::

:::{rul} The nag off is kept in RAM to the unplugging
:id: RUL-nag_off_to_unplugging
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

The nag off is kept in RAM to the unplugging ({need}`RUL-nag_off_holds_once_full`).
:::

:::{rul} Once full, a phone's nag on no longer undoes the nag off
:id: RUL-nag_off_holds_once_full
:status: ruled
:verify: required
:tags: charge_window
:aliases: XL-37

Once full, a phone's nag on no longer undoes the nag off — the app ticks its box again at full, for the next charge
({need}`RUL-app_nag_ticks_itself`).
:::

### The charge before the plug

```{needtable}
:tags: before_plug
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The charge before the plug is the first source that applies
:id: RUL-before_plug_first_that_applies
:status: ruled
:verify: required
:tags: before_plug
:aliases: XL-38

The charge **before the plug** is the first of these that applies: plugged in again before any reading off the cable, the
count's last value; the last reading on battery; the battery log's newest reading off the cable; the first reading on the cable.
:::

:::{rul} Plugged in again before any reading: the count's last value
:id: RUL-before_plug_replugged
:status: ruled
:verify: required
:tags: before_plug
:aliases: XL-38

Plugged in again before any reading off the cable, the charge before the plug is the count's last value.
:::

:::{rul} The last reading on battery, when under 10 min old
:id: RUL-before_plug_last_reading
:status: ruled
:verify: required
:tags: before_plug
:aliases: XL-38

The charge before the plug is the last reading on battery when it is under 10 min old (the X1 was on).
:::

:::{rul} Woken by the cable: the battery log's newest reading off the cable
:id: RUL-before_plug_from_log
:status: ruled
:verify: required
:tags: before_plug
:aliases: XL-38

Woken by the cable, the charge before the plug is the battery log's newest reading off the cable, whatever its age.
:::

:::{rul} The charge before the plug is never a loaded line
:id: RUL-before_plug_never_loaded
:status: ruled
:verify: required
:tags: before_plug
:aliases: XL-38

The charge before the plug is never a loaded line of the battery log ({need}`RUL-load_lines_marked`).
:::

:::{rul} The log's reading is an estimate when the cable came in since
:id: RUL-before_plug_log_estimate
:status: ruled
:verify: required
:tags: before_plug
:aliases: XL-38

The charge before the plug taken from the battery log is an estimate when the log has the cable in since, the controller
having started in the middle of a charge.
:::

:::{rul} With no reading in the log: the first on the cable, by the table
:id: RUL-before_plug_from_cable
:status: ruled
:verify: required
:tags: before_plug
:aliases: XL-38

With no reading off the cable in the battery log, the charge before the plug is the first reading on the cable by the
table, nothing taken off.
:::

:::{rul} The first reading on the cable is an estimate
:id: RUL-before_plug_cable_estimate
:status: ruled
:verify: required
:tags: before_plug
:aliases: XL-38

The charge before the plug taken from the first reading on the cable is an estimate, and it reads high.
:::

:::{rul} The charge before the plug is kept as a voltage when it was read, not counted
:id: RUL-before_plug_kept_as_voltage
:status: ruled
:verify: required
:tags: before_plug
:aliases: XL-38

The charge before the plug is kept as a voltage when it was read, not counted, and read by the table in use when told or
used: the plug's own push may bring another table.
:::

### The charge's result and the battery cycles

```{needtable}
:tags: cycles
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A charge's result is complete one minute after the unplugging
:id: RUL-charge_result_complete
:status: ruled
:verify: device
:tags: cycles
:aliases: XL-38

A charge's **result** is complete with the reading one minute after the unplugging ({need}`RUL-log_line_after_unplugging`),
which is its charge after.
:::

:::{rul} Plugged in again within that minute, the result is as counted
:id: RUL-charge_result_replugged
:status: ruled
:verify: required
:tags: cycles
:aliases: XL-38

Plugged in again before the reading one minute after the unplugging, a charge's result is as counted, an estimate.
:::

:::{rul} A charge's gain of 5 % or more is added to the battery cycles
:id: RUL-gain_added_to_cycles
:status: ruled
:verify: required
:tags: cycles
:aliases: XL-38

Once a charge's result is complete, its gain — the charge after less the charge before the plug — is added to the
**battery cycles** if it is 5 % or more (no write for a short charge).
:::

:::{rul} The battery cycles are equivalent full cycles in hundredths
:id: RUL-cycles_in_hundredths
:status: ruled
:verify: required
:tags: cycles
:aliases: XL-38

The battery cycles are equivalent full cycles in hundredths.
:::

:::{rul} The cycles and the last charge are one small file in the flash
:id: RUL-cycles_one_small_file
:status: ruled
:verify: required
:tags: cycles
:aliases: XL-38

The cycles and the last charge are one small file in the controller's flash (`/x1cycles`).
:::

:::{rul} The cycles' file is written only at the end of a charge that counts
:id: RUL-cycles_written_at_charge_end
:status: ruled
:verify: device
:tags: cycles
:aliases: XL-38

The file of the cycles and the last charge is written at the end of a charge that gained 5 % or more and by the serial port's
`C` ({need}`RUL-serial_cycles_written_at_once`), at no other time.
:::

:::{rul} Each of the controller's small files is replaced whole
:id: RUL-small_files_replaced_whole
:status: ruled
:verify: device
:tags: cycles
:aliases: XL-38

Each of the controller's small files — the cycles, the table, the charging curve, the morning start, the watchdog's last
restart — is written under a second name, read back
and renamed over the old one: one whole copy is there at every instant.
:::

:::{rul} What is told of the last charge
:id: RUL-last_charge_fields
:status: ruled
:verify: required
:tags: cycles
:aliases: XL-38

The last charge is told as: before, after, minutes on the cable, minutes past 80 %, the nag off, counted (`app.md`
{need}`RUL-msg_81_charge_flags`, {need}`RUL-msg_81_since_unplugging`).
:::

:::{rul} The last charge is told at every push until the next plug
:id: RUL-last_charge_every_push
:status: ruled
:verify: device
:tags: cycles
:aliases: XL-38

The last charge is told at every push after the unplugging's until the next plug; one that gained under 5 % is in RAM only
({need}`RUL-cycles_written_at_charge_end`), so after the controller's next start the last one that counted is told instead.
:::

:::{rul} The last charge is shown by `i`
:id: RUL-last_charge_shown_by_i
:status: ruled
:verify: device
:tags: cycles
:aliases: XL-38

The last charge is shown by `i`.
:::

### The charge at a switch-off and a switch-on

```{needtable}
:tags: rest_reading
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A window opens just before every switch-off but the one for the bootloader's drive
:id: RUL-window_at_every_switch_off
:status: ruled
:verify: device
:tags: rest_reading
:aliases: XL-39

**A window just before every switch-off** — by the button and below 3.3 V alike ({need}`RUL-empty_switches_off`) — but not on
the way to the bootloader's drive ({need}`RUL-bootloader_closes_file_first`).
:::

:::{rul} At a switch-off: vibrations, file closed, receiver off, then the window
:id: RUL-switch_off_order
:status: ruled
:verify: device
:tags: rest_reading
:aliases: XL-39

At a switch-off the two short vibrations come first, then the file closed and the receiver off, then the window with its
own light ({need}`RUL-push_light_waiting`).
:::

:::{rul} Unplugged, the X1 switches off when the switch-off's window ends
:id: RUL-off_when_window_ends
:status: ruled
:verify: required
:tags: rest_reading
:aliases: XL-39

Unplugged, the X1 switches off when the switch-off's window ends ({need}`RUL-off_controller_asleep`); with no phone, after its
60 s ({need}`RUL-window_60_s_from_last_cause`).
:::

:::{rul} The switch-off's charge is read with the receiver off
:id: RUL-switch_off_charge_at_rest
:status: ruled
:verify: device
:tags: rest_reading
:aliases: XL-39

The charge the X1 tells in the switch-off's window is read with the receiver off, the nearest to rest the X1 can give
({need}`RUL-charge_on_the_cable`).
:::

:::{rul} At every switch-on the charge is read before the receiver starts
:id: RUL-switch_on_charge_at_rest
:status: ruled
:verify: device
:tags: rest_reading
:aliases: XL-39

At every switch-on the charge is read once **before the receiver starts**, but at a switch-on while the receiver is awake for
its time alone ({need}`RUL-receiver_woken_for_time`), when none is read or told; on the cable it is the count ({need}`RUL-switch_on_charge_on_cable`).
:::

:::{rul} At a switch-on on the cable, that charge is the count
:id: RUL-switch_on_charge_on_cable
:status: ruled
:verify: device
:tags: rest_reading
:aliases: XL-39

At a switch-on on the cable, the charge read before the receiver starts is the count ({need}`RUL-charge_on_the_cable`).
:::

:::{rul} The switch-on's charge is told at every push until the next switch-on or start
:id: RUL-switch_on_charge_told
:status: ruled
:verify: device
:tags: rest_reading
:aliases: XL-39

The charge read at the switch-on is told at every push until the next switch-on or the controller's next start (it is in RAM
only), beside the charge in force (`app.md` {need}`RUL-msg_81_charge_at_switch_on`): with the power-off's, the phone has what
the X1 lost while off (the self-discharge over long intervals).
:::

:::{con} What the readings at the switch-off and the switch-on can tell
:id: CON-rest_readings_miss_relaxation
:status: ruled
:tags: rest_reading
:follows_from: RUL-switch_off_charge_at_rest, RUL-switch_on_charge_at_rest

The switch-off's reading and the switch-on's are both rest readings, the first taken a minute or less after the load, the second
after the whole time off: the last hours of relaxation are not in the first, so a few days off say little, months off say it.
:::

### Off

```{needtable}
:tags: off_state
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Off and unplugged, the controller is in its deepest sleep once nothing keeps it awake
:id: RUL-off_controller_asleep
:status: ruled
:verify: required
:tags: off_state
:aliases: XL-10

Off, the controller is in its deepest sleep, once nothing keeps it awake: the cable, a push window, the minute after an
unplugging ({need}`RUL-charge_result_complete`), a press and the charge it shows, or the receiver to be asked for its time
({need}`RUL-time_ask_before_sleep`).
:::

:::{rul} Off, only the receiver's backup supply, the RTC chip and the sleeping controller and LoRa chip are powered
:id: RUL-off_what_stays_powered
:status: ruled
:verify: device
:tags: off_state
:aliases: XL-10

Off, everything is unpowered but the receiver's backup supply (deep sleep, ~13 µA by Quectel), the RTC chip
({need}`RUL-clock_is_rtc_chip`, under a microamp), and the controller and the LoRa chip, both asleep
({need}`RUL-off_controller_asleep`, {need}`RUL-lora_chip_sleeps`).
:::

:::{con} Off, the receiver keeps its clock, its last position and the orbits
:id: CON-off_receiver_keeps
:status: ruled
:tags: off_state
:aliases: XL-10
:follows_from: RUL-off_what_stays_powered

Off, the receiver keeps its clock, its last position and the satellites' orbits.
:::

:::{rul} The button, the cable or the morning start's alarm wakes the X1
:id: RUL-off_what_wakes
:status: ruled
:verify: device
:tags: off_state
:aliases: XL-10

Off, the button, the cable or the morning start's alarm ({need}`RUL-alarm_wakes_deepest_sleep`) wakes the controller.
:::

:::{con} A switch-on is no cold start
:id: CON-switch_on_no_cold_start
:status: ruled
:tags: off_state
:follows_from: CON-off_receiver_keeps

A switch-on is no cold start: outdoors after a night, the first fix in 3.4 s.
:::

### The battery log

```{needtable}
:tags: battery_log
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} One battery log of the cell's life
:id: RUL-log_of_the_cells_life
:status: ruled
:verify: device
:tags: battery_log
:aliases: XL-11

**One battery log** of the cell's life: charging, unplugging, logging, switch-off and switch-on, with a fix or without.
:::

:::{rul} A log line at each new 10 mV step the way the voltage moves
:id: RUL-log_line_voltage_step
:status: ruled
:verify: required
:tags: battery_log
:aliases: XL-11

A line is kept at each new 10 mV step in the direction the voltage is moving.
:::

:::{rul} A log line at a reversal of the voltage only after 20 mV
:id: RUL-log_line_reversal
:status: ruled
:verify: required
:tags: battery_log
:aliases: XL-11

A line is kept at a reversal of the voltage's direction only after 20 mV.
:::

:::{rul} While logging off the cable, a log line at each 0.2 °C from the last line's
:id: RUL-log_line_temperature
:status: ruled
:verify: required
:tags: battery_log
:aliases: XL-11

While logging off the cable, a line is kept at a temperature 0.2 °C from the last line's, or at the first one when the last
line had none.
:::

:::{con} No log line for the temperature on the cable
:id: CON-log_no_temperature_charging
:status: ruled
:tags: battery_log
:aliases: XL-11
:follows_from: RUL-log_line_temperature

On the cable, charging or not, no line is kept for the temperature.
:::

:::{rul} A log line at every change of state
:id: RUL-log_line_state_change
:status: ruled
:verify: required
:tags: battery_log
:aliases: XL-11

A line is kept at every change of state: the cable, the charger, the logger.
:::

:::{rul} A log line every hour
:id: RUL-log_line_every_hour
:status: ruled
:verify: required
:tags: battery_log
:aliases: XL-11

A line is kept every hour.
:::

:::{rul} Log lines at the switch-on, before the receiver starts and as it does
:id: RUL-log_lines_switch_on
:status: ruled
:verify: device
:tags: battery_log
:aliases: XL-11

At the switch-on a line is kept before the receiver starts and as it does; only the second when the receiver is already awake
for its time alone ({need}`RUL-switch_on_charge_at_rest`).
:::

:::{rul} A log line at the switch-off
:id: RUL-log_line_switch_off
:status: ruled
:verify: device
:tags: battery_log
:aliases: XL-11

A line is kept at the switch-off.
:::

:::{rul} A log line one minute after an unplugging
:id: RUL-log_line_after_unplugging
:status: ruled
:verify: device
:tags: battery_log
:aliases: XL-11

A line is kept one minute after an unplugging: the charge's end ({need}`RUL-charge_result_complete`).
:::

:::{rul} From which line the voltage's steps and the hour count
:id: RUL-log_steps_count_from
:status: ruled
:verify: required
:tags: battery_log
:aliases: XL-11

The voltage's steps and the hour count from the last line that the voltage, the hour, the first reading after a boot line
({need}`RUL-log_boot_line`), the switch-on or a change of the logger or the cable made.
:::

:::{rul} A line for the temperature moves no step, hour or direction
:id: RUL-log_temperature_moves_nothing
:status: ruled
:verify: required
:tags: battery_log
:aliases: XL-11

A line for the temperature moves neither the voltage's steps nor the hour, nor the direction.
:::

:::{rul} Off the cable the log's voltage is the mean of the last six readings
:id: RUL-log_voltage_mean
:status: ruled
:verify: required
:tags: battery_log
:aliases: XL-11

Off the cable the voltage is the mean of the last minute's six readings, of fewer just after it is begun anew
({need}`RUL-log_mean_begun_anew`); the lines at the switch-on, at the switch-off and one minute after an unplugging are of a
single reading.
:::

:::{rul} The voltage's mean is begun anew at each change of state
:id: RUL-log_mean_begun_anew
:status: ruled
:verify: device
:tags: battery_log
:aliases: XL-11

The mean of the voltage's readings is begun anew at each change of state.
:::

### The battery log's time

```{needtable}
:tags: log_time
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Each log line carries the seconds since this start of the controller
:id: RUL-log_line_seconds
:status: ruled
:verify: required
:tags: log_time
:aliases: XL-11a

**Time without trusting the clock**: each line but a boot line ({need}`RUL-log_line_boot`) carries the seconds since this start of
the controller, counted again from a new boot line after 48 days and after a load ({need}`RUL-load_new_boot_line`).
:::

:::{rul} A start of the controller writes a boot line before its first other line
:id: RUL-log_boot_line
:status: ruled
:verify: required
:tags: log_time
:aliases: XL-11a

A start writes a **boot line** just before its first other line, with its number and the RTC's UTC if it is trusted and that
other line is no anchor ({need}`RUL-log_anchor_line`); a start with no other line writes none.
:::

:::{rul} Every setting of the clock writes an anchor line
:id: RUL-log_anchor_line
:status: ruled
:verify: device
:tags: log_time
:aliases: XL-11a

Every setting of the clock writes an **anchor line**, "second N = UTC T".
:::

:::{rul} A whole boot is dated by its last anchor
:id: RUL-log_dated_by_last_anchor
:status: ruled
:verify: required
:tags: log_time
:aliases: XL-11a

A reader dates a whole boot, the lines before the anchor included, by the boot's **last anchor** — a fix's when there was
one, since the receiver's own clock drifts while off.
:::

### The app's table

```{needtable}
:tags: battery_table
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The X1 holds no ageing model
:id: RUL-no_ageing_model
:status: ruled
:verify: none
:omit_reason: says what the X1 does not hold; nothing to assert
:tags: battery_table
:aliases: XL-40

The X1 holds no ageing model.
:::

:::{rul} The app's table is checked against damage alone
:id: RUL-table_checked_for_damage
:status: ruled
:verify: required
:tags: battery_table
:aliases: XL-40

The only check of **the app's table** is against damage: complete, its CRC-16 right, 2 to 128 values, every value 0–100, 0 % at
3.30 V, never lower at a higher voltage, 100 % at the last, the drain not 0.
:::

:::{rul} No limit on the table's capacity or drain
:id: RUL-table_no_limits
:status: ruled
:verify: required
:tags: battery_table
:aliases: XL-40

**No limit on the capacity or the drain** of the app's table, but that a drain of 0 is refused as damage
({need}`RUL-table_checked_for_damage`).
:::

:::{rul} The app's table is kept in the controller's flash
:id: RUL-table_kept_in_flash
:status: ruled
:verify: device
:tags: battery_table
:aliases: XL-40

The app's table is kept in the controller's flash beside the cycles.
:::

:::{rul} A table is written at most once a day
:id: RUL-table_written_once_a_day
:status: ruled
:verify: required
:tags: battery_table
:aliases: XL-40

A table is written at most once a day, but for the first from the app and one from a full run
({need}`RUL-table_full_run_at_once`).
:::

:::{rul} A table is written only for a change of 1 % or more
:id: RUL-table_written_for_a_change
:status: ruled
:verify: required
:tags: battery_table
:aliases: XL-40

A table is written only for a change of 1 % or more — the drain by 1 % of itself, or any step by a whole percent — or of the
number of its steps, but for the first from the app and one from a full run ({need}`RUL-table_full_run_at_once`).
:::

:::{rul} A table from a full run is written at once
:id: RUL-table_full_run_at_once
:status: ruled
:verify: required
:tags: battery_table
:aliases: XL-40

A table from a full run is written at once.
:::

:::{rul} At every push the X1 tells which table it uses
:id: RUL-push_tells_table
:status: ruled
:verify: device
:tags: battery_table
:aliases: XL-40

At every push the X1 tells which table it uses ({need}`RUL-msg_81_table_crc`).
:::

### The charging curve

```{needtable}
:tags: charging_curve
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The charging curve: one curve from empty to the charger's "done"
:id: RUL-curve_empty_to_done
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

**The charging curve**: one curve from empty to the charger's "done", along the seconds of charging with the logger off.
:::

:::{rul} No start of a taper is looked for
:id: RUL-curve_no_taper
:status: ruled
:verify: none
:omit_reason: says what is not looked for; nothing to assert
:tags: charging_curve
:aliases: XL-43

No start of a taper is looked for in the charging curve.
:::

:::{rul} The X1 learns nothing about charging: the curve is the app's
:id: RUL-curve_is_the_apps
:status: ruled
:verify: none
:omit_reason: says what the X1 does not do (it learns nothing); nothing to assert
:tags: charging_curve
:aliases: XL-38, XL-43

The X1 learns nothing about charging: the curve is the app's ({need}`RUL-log_curve_worked_out`).
:::

:::{rul} The charging curve has a point every 2 %, 51 in all
:id: RUL-curve_51_points
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The charging curve has a point every 2 % from 0 to 100 %, 51.
:::

:::{rul} A point of the curve: the seconds from empty and the cable's voltage
:id: RUL-curve_point_fields
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

A point of the charging curve is the seconds from empty (uint16), and the cable's voltage there in 10 mV steps from 3.30 V
(uint8; 255: not known).
:::

:::{rul} The curve is entered at the charge before the plug
:id: RUL-curve_entered_before_plug
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The charging curve is **entered** at the charge before the plug ({need}`RUL-before_plug_first_that_applies`).
:::

:::{rul} The curve is walked by the seconds the charger is busy
:id: RUL-curve_walked_by_clock
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The charging curve is **walked by the clock**: the seconds the charger is busy.
:::

:::{rul} With the logger on, a second gives the curve's gain less the drain's
:id: RUL-curve_walk_logger_on
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

With the logger on a second gives the curve's gain there less the drain's ({need}`RUL-drain_from_the_app`) — no current is
assumed.
:::

:::{rul} The place on the curve is bounded by the voltage, 30 mV to each side
:id: RUL-curve_bounded_by_voltage
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The place is **bounded by the voltage** (after the first seconds the voltage places the X1 on the curve): with the logger
off and the charger busy, from 120 s after the plug, wherever the curve's voltage is known and the cable's is more than
30 mV below the curve's last, the place is kept within what the curve gives for the cable's voltage less 30 mV and plus
30 mV (a charge begun part-way runs a little under the curve).
:::

:::{rul} An estimated charge before the plug is replaced by the voltage's place
:id: RUL-curve_replaces_estimate
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

A charge before the plug that was an estimate is replaced by the place the voltage gives, and is one no longer.
:::

:::{rul} Between points not known, the place is only held between them
:id: RUL-curve_held_between_known
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

Where the voltage less 30 mV or plus 30 mV ({need}`RUL-curve_bounded_by_voltage`) falls between two known points that are not
neighbours, or before the first known one, the place is on that side only held between them.
:::

:::{rul} Between points not known, no estimate is replaced
:id: RUL-curve_unknown_keeps_estimate
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

Where the voltage less 30 mV or plus 30 mV ({need}`RUL-curve_bounded_by_voltage`) falls between two known points that are not
neighbours, or before the first known one, no estimate is replaced.
:::

:::{rul} On the cable the voltage moves each second a quarter of the way to the new reading
:id: RUL-cable_voltage_smoothed
:status: ruled
:verify: device
:tags: charging_curve
:aliases: XL-43

On the cable the voltage in use moves each second a quarter of the way to the new reading; it is the one the log keeps there and
the one the count is given.
:::

:::{rul} The voltage that bounds the place is the cable's smoothed one
:id: RUL-curve_smoothed_voltage
:status: ruled
:verify: device
:tags: charging_curve
:aliases: XL-43

The voltage that bounds the place is the cable's smoothed one ({need}`RUL-cable_voltage_smoothed`), which the log keeps ({need}`RUL-log_of_the_cells_life`).
:::

:::{rul} The place is kept as the seconds walked from the entry
:id: RUL-curve_place_as_seconds
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The place is kept as the seconds walked from the entry: a table or a curve that comes during the charge — at the plug's own
push — is used for the whole of it.
:::

:::{rul} With the charger idle the place stands
:id: RUL-curve_idle_place_stands
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

With the charger idle the place stands.
:::

:::{rul} With the drain above the curve's gain the place goes back
:id: RUL-curve_place_goes_back
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

With the logger on and the drain above the curve's gain the place goes back.
:::

:::{rul} The charge told never falls during a charge
:id: RUL-charge_told_never_falls
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The charge told never falls during a charge, but for the one exception of {need}`RUL-charge_told_falls_once`.
:::

:::{rul} The charge told stops at 99 % until the charger is done
:id: RUL-charge_told_stops_at_99
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The charge told stops at 99 % until the charger is done, unless the charge before the plug was already 100 %: it does not fall
then ({need}`RUL-charge_told_never_falls`).
:::

:::{rul} The charger done, the charge told is 100 %
:id: RUL-charge_told_100_when_done
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

Once the charger is done, the charge told is 100 %.
:::

:::{rul} A guessed charge before the plug, put lower by the voltage, falls once
:id: RUL-charge_told_falls_once
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

A guessed charge before the plug that the voltage puts lower is the one exception: the charge told falls there, once.
:::

:::{rul} When the charge told falls, the nag's marks begin again
:id: RUL-nag_marks_begin_again
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

When the charge told falls, the nag's marks begin again.
:::

:::{rul} Until the app sent a curve, a new X1's is in use
:id: RUL-curve_of_a_new_x1
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

**Until the app sent one**, the charging curve is a new X1's (the maker fits the same battery in all), metered from empty to
the charger's stop, 11,270 s: `reference/charging_curve.csv`.
:::

:::{rul} A new X1's curve is the same as the app's seed
:id: RUL-curve_same_as_seed
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The new X1's charging curve is the same as the app's seed ({need}`RUL-log_curve_seed`).
:::

:::{rul} The app's curve is checked against damage alone
:id: RUL-curve_checked_for_damage
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The app's charging curve is checked against damage alone, as the table ({need}`RUL-table_checked_for_damage`): whole, its
CRC-16, the seconds rising from 0, the voltage never falling.
:::

:::{rul} The app's curve is kept in the controller's flash
:id: RUL-curve_kept_in_flash
:status: ruled
:verify: device
:tags: charging_curve
:aliases: XL-43

The app's charging curve is kept in the controller's flash beside the table (`/x1curve`).
:::

:::{rul} The first curve from the app is written at once
:id: RUL-curve_first_written_at_once
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

The first charging curve from the app is written at once.
:::

:::{rul} After the first, a curve is written when it differs
:id: RUL-curve_written_when_differs
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

After the first, a charging curve from the app is written when it differs.
:::

:::{rul} After the first, a curve is written at most once a day
:id: RUL-curve_written_once_a_day
:status: ruled
:verify: required
:tags: charging_curve
:aliases: XL-43

After the first, a charging curve from the app is written at most once a day.
:::

:::{rul} A refused curve ends the push with its error light
:id: RUL-refused_curve_error_light
:status: ruled
:verify: device
:tags: charging_curve
:aliases: XL-43

A refused charging curve ends the push with its error light, as a refused table.
:::

:::{rul} The curve's CRC-16 is told at every push
:id: RUL-push_tells_curve
:status: ruled
:verify: device
:tags: charging_curve
:aliases: XL-43

The charging curve's CRC-16 is told at every push (0: the X1's own).
:::

:::{rul} The curve's CRC-16 is shown by `i`, with the place
:id: RUL-curve_shown_by_i
:status: ruled
:verify: device
:tags: charging_curve
:aliases: XL-43

The charging curve's CRC-16 is shown by `i`, with the place.
:::

### The drain while logging

```{needtable}
:tags: drain
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The drain while logging is the one the app sent with the table
:id: RUL-drain_from_the_app
:status: ruled
:verify: required
:tags: drain
:aliases: XL-36

The drain while logging, learnt by the app alone, is the one the app sent with the table ({need}`RUL-table_the_app_sent_last`;
`app.md` {need}`RUL-app_table_drain`).
:::

:::{rul} Until the app sent a drain, it is 1.86 % an hour
:id: RUL-drain_of_a_new_x1
:status: ruled
:verify: required
:tags: drain
:aliases: XL-36

Until the app sent one, the drain while logging is 1.86 % an hour, a new X1's, 53.7 h from full.
:::

:::{rul} The drain is told at each push
:id: RUL-push_tells_drain
:status: ruled
:verify: device
:tags: drain
:aliases: XL-36

The drain while logging is told at each push.
:::

:::{rul} The drain is shown by `i`
:id: RUL-drain_shown_by_i
:status: ruled
:verify: device
:tags: drain
:aliases: XL-36

The drain while logging is shown by `i`.
:::

## 5. The track files

```{needtable}
:tags: track_files
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A new file at every switch-on
:id: RUL-new_file_at_switch_on
:status: ruled
:verify: required
:tags: track_files
:aliases: XL-12

A new file starts at every switch-on, with its first fix ({need}`RUL-file_named_by_first_fix`): a switch-on without a fix
makes none.
:::

:::{rul} A new file at 00:00 UTC: no file spans two days
:id: RUL-new_file_at_midnight
:status: ruled
:verify: required
:tags: track_files
:aliases: XL-12

A new file starts at 00:00 UTC. 🔑 No file spans two days, so that a reader can pair `RMC` with `GGA` by the time of day
alone.
:::

:::{rul} A file is named by its first fix, in UTC
:id: RUL-file_named_by_first_fix
:status: ruled
:verify: required
:tags: track_files
:aliases: XL-12

A file is named by its first fix: `X1_YYYY-MM-DD_HHMMSS.nmea`, UTC.
:::

:::{rul} A clock set right backwards starts a new file
:id: RUL-new_file_clock_set_back
:status: ruled
:verify: required
:tags: track_files
:aliases: XL-12

A clock set right by more than a few seconds backwards also starts a new file.
:::

:::{rul} A fix lost and found again goes on in the same file
:id: RUL-lost_fix_same_file
:status: ruled
:verify: required
:tags: track_files
:aliases: XL-12

A fix lost and found again goes on in the same file.
:::

### The NMEA file

```{needtable}
:tags: nmea_file
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The NMEA file begins with the logger's own header line
:id: RUL-nmea_header_line
:status: ruled
:verify: required
:tags: nmea_file
:aliases: XL-13

The content of the NMEA file begins with `$PX1LG,3,MeshTracker X1 logger,<version>`.
:::

:::{rul} Per fix, an RMC and a GGA
:id: RUL-nmea_rmc_gga
:status: ruled
:verify: required
:tags: nmea_file
:aliases: XL-13

Then, per fix, the NMEA file has `$GNRMC` + `$GNGGA`.
:::

:::{rul} Per fix, a GST with the semi-major axis alone
:id: RUL-nmea_gst
:status: ruled
:verify: required
:tags: nmea_file
:aliases: XL-13

Per fix, the NMEA file has `$GNGST` with the semi-major axis alone filled in.
:::

:::{rul} 999.9 in the GST: no error estimate for that second
:id: RUL-nmea_gst_none
:status: ruled
:verify: required
:tags: nmea_file
:aliases: XL-13

A semi-major axis of 999.9 in `$GNGST`: none for that second.
:::

:::{rul} Per fix, the logger's own line with the pressure
:id: RUL-nmea_pressure_line
:status: ruled
:verify: required
:tags: nmea_file
:aliases: XL-13

Per fix, the NMEA file has the logger's own line, `$PX1BA,<time>,<hPa to 4 decimals>`.
:::

:::{rul} 9999.9999 in the pressure line: no barometer reading that second
:id: RUL-nmea_pressure_none
:status: ruled
:verify: required
:tags: nmea_file
:aliases: XL-13

A pressure of 9999.9999 in `$PX1BA`: no barometer reading that second.
:::

:::{rul} The NMEA file's lines end in CRLF
:id: RUL-nmea_crlf
:status: ruled
:verify: required
:tags: nmea_file
:aliases: XL-13

The lines of the NMEA file end in CRLF.
:::

:::{rul} The NMEA file's checksums are valid
:id: RUL-nmea_checksums
:status: ruled
:verify: required
:tags: nmea_file
:aliases: XL-13

The checksums in the NMEA file are valid.
:::

:::{rul} The NMEA file's times have 3 decimals
:id: RUL-nmea_times_3_decimals
:status: ruled
:verify: required
:tags: nmea_file
:aliases: XL-13

The times in the NMEA file are to 3 decimals.
:::

### The GPX file

```{needtable}
:tags: gpx_file
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The same track as GPX 1.1, plain, no extensions
:id: RUL-gpx_plain
:status: ruled
:verify: required
:tags: gpx_file
:aliases: XL-13a

The same track as **GPX 1.1, plain, no extensions**: `X1_….gpx`.
:::

:::{rul} The GPX file has one trk, named as the file
:id: RUL-gpx_one_trk
:status: ruled
:verify: required
:tags: gpx_file
:aliases: XL-13a

The GPX file has one `trk`, named as the file.
:::

:::{rul} Each fix is a trkpt with ele, time, sat and hdop
:id: RUL-gpx_trkpt_fields
:status: ruled
:verify: required
:tags: gpx_file
:aliases: XL-13a

In the GPX file each fix is a `trkpt` with `ele`, `time`, `sat` and `hdop`.
:::

:::{rul} The GPX file's degrees have 8 decimals
:id: RUL-gpx_degrees_8_decimals
:status: ruled
:verify: required
:tags: gpx_file
:aliases: XL-13a

The GPX file's degrees are to 8 decimals, so nothing of the position is lost.
:::

:::{con} What GPX has no field for is in the NMEA file alone
:id: CON-gpx_leaves_to_nmea
:status: ruled
:tags: gpx_file
:aliases: XL-13a
:follows_from: RUL-gpx_trkpt_fields, RUL-nmea_rmc_gga, RUL-nmea_gst, RUL-nmea_pressure_line

Speed, course, error estimate and pressure, for which GPX has no field, are in the NMEA file alone.
:::

:::{rul} More than 60 s without a fix begins a new trkseg
:id: RUL-gpx_trkseg_after_gap
:status: ruled
:verify: required
:tags: gpx_file
:aliases: XL-13a

In the GPX file, more than 60 s without a fix begins a new `trkseg`.
:::

:::{rul} A stretch that cannot be read back begins a new trkseg
:id: RUL-gpx_trkseg_after_unreadable
:status: ruled
:verify: required
:tags: gpx_file
:aliases: XL-13a

In the GPX file, a stretch that cannot be read back begins a new `trkseg`.
:::

:::{rul} Every GPX point takes 160 bytes
:id: RUL-gpx_point_160_bytes
:status: ruled
:verify: required
:tags: gpx_file
:aliases: XL-13a

Every point of the GPX file takes 160 bytes, blanks filling it.
:::

:::{rul} A GPX point that cannot be read is blanks alone
:id: RUL-gpx_unreadable_point_blank
:status: ruled
:verify: required
:tags: gpx_file
:aliases: XL-13a

A point of the GPX file that cannot be read is blanks alone.
:::

### Fixed lines and the full flash

```{needtable}
:tags: track_flash
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Every line of a fix has a fixed width
:id: RUL-line_width_fixed
:status: ruled
:verify: required
:tags: track_flash
:aliases: XL-14

Every line of a fix has a fixed width: in the NMEA file each kind of sentence its own, in the GPX file every point the same
({need}`RUL-gpx_point_160_bytes`).
:::

:::{rul} In the NMEA file a stretch that cannot be read back comes out as void sentences
:id: RUL-unreadable_stretch_void
:status: ruled
:verify: required
:tags: track_flash
:aliases: XL-14

In the NMEA file a stretch that cannot be read back comes out as void sentences (`RMC` status `V`, `GGA` quality 0, time 235959.999),
which every reader drops; in the GPX file it is blanks ({need}`RUL-gpx_unreadable_point_blank`).
:::

:::{rul} When the flash is full the oldest file goes, whole
:id: RUL-full_flash_drops_oldest
:status: ruled
:verify: required
:tags: track_flash
:aliases: XL-15

When the flash is full **the oldest file goes, whole**.
:::

:::{rul} What the drive shows at plug-in is complete
:id: RUL-drive_shows_complete_files
:status: ruled
:verify: required
:tags: track_flash
:aliases: XL-15

When the flash is full and the oldest file goes, what the drive shows at plug-in is complete: no file whose beginning has gone
({need}`RUL-file_needs_first_sector`). What the logging takes from a file while the drive shows it comes out as a stretch that
cannot be read back ({need}`RUL-unreadable_stretch_void`).
:::

:::{rul} A sector that does not take its header is tried again at the next fix
:id: RUL-sector_header_retried
:status: ruled
:verify: required
:tags: track_flash
:aliases: XL-15

A sector that does not take its header is tried again at the next fix: a flash that erases but does not write costs one
sector, not the ring.
:::

## 6. The USB drive

```{needtable}
:tags: drive
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The USB drive is a read-only FAT32 volume
:id: RUL-drive_volume
:status: ruled
:verify: device
:tags: drive
:aliases: XL-16

The USB drive is a read-only FAT32 volume.
:::

:::{rul} The volume is `X1 LOGGER`
:id: RUL-drive_volume_name
:status: ruled
:verify: required
:tags: drive
:aliases: XL-16

The drive's volume is `X1 LOGGER`.
:::

:::{rul} The drive is made up as it is read
:id: RUL-drive_made_up_as_read
:status: ruled
:verify: required
:tags: drive
:aliases: XL-16

The drive is made up as it is read.
:::

:::{rul} The drive is there whether the logger is on or off
:id: RUL-drive_there_on_or_off
:status: ruled
:verify: device
:tags: drive
:aliases: XL-16

The drive is there whether the logger is on or off, but for the 5 s it is taken away at a new PIN
({need}`RUL-pin_new_drive_shown_again`) and after a load ({need}`RUL-load_drive_shown_again`).
:::

:::{rul} The tracks are in two folders, `NMEA` and `GPX`, always both
:id: RUL-drive_two_folders
:status: ruled
:verify: required
:tags: drive
:aliases: XL-16

The tracks are in two folders, **`NMEA`** and **`GPX`**, always both.
:::

:::{rul} The two folders have the same tracks
:id: RUL-drive_same_tracks_in_both
:status: ruled
:verify: required
:tags: drive
:aliases: XL-16

The two folders have the same tracks in each ({need}`RUL-nmea_rmc_gga`, {need}`RUL-gpx_plain`).
:::

### The battery log's file

```{needtable}
:tags: battery_file
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} `X1_battery.csv` in the drive's root is the whole battery log
:id: RUL-battery_file
:status: ruled
:verify: required
:tags: battery_file
:aliases: XL-16

In the drive's root is **`X1_battery.csv`** (one file): the whole battery log ({need}`RUL-log_of_the_cells_life`).
:::

:::{rul} `X1_battery.csv` has the oldest line first
:id: RUL-battery_file_oldest_first
:status: ruled
:verify: required
:tags: battery_file
:aliases: XL-16

`X1_battery.csv` has the oldest line first.
:::

:::{rul} What a line of `X1_battery.csv` holds
:id: RUL-battery_file_columns
:status: ruled
:verify: required
:tags: battery_file
:aliases: XL-16

A line of `X1_battery.csv` holds: boot, seconds, UTC, the kind of line, millivolts, °C, percent, logger on, plugged in,
charging, one minute after unplugging, loaded.
:::

:::{rul} A line of `X1_battery.csv` has its UTC when the boot has an anchor or its boot line a UTC
:id: RUL-battery_file_utc
:status: ruled
:verify: required
:tags: battery_file
:aliases: XL-16

A line of `X1_battery.csv` has its UTC when the boot has an anchor, or its boot line a UTC ({need}`RUL-log_boot_line`).
:::

:::{rul} The percents of `X1_battery.csv` are by the table in use at the plug-in
:id: RUL-battery_file_percent
:status: ruled
:verify: required
:tags: battery_file
:aliases: XL-16, XL-17

The percents of `X1_battery.csv` are by the table in use at the plug-in, or when the drive was last shown again
({need}`RUL-drive_files_at_plug_in`): a table that comes later shows the next time the drive is shown.
:::

:::{rul} Every line of `X1_battery.csv` but the heading has the same width
:id: RUL-battery_file_same_width
:status: ruled
:verify: required
:tags: battery_file
:aliases: XL-16

Every line of `X1_battery.csv` but the heading has the same width, blanks filling what it lacks.
:::

:::{rul} A line that cannot be read is of kind `X`
:id: RUL-battery_file_unreadable_line
:status: ruled
:verify: required
:tags: battery_file
:aliases: XL-16

In `X1_battery.csv` a line that cannot be read is of kind `X`.
:::

### The files' dates

```{needtable}
:tags: drive_dates
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Each file's date is its last write, but for the files with no time
:id: RUL-file_date_last_write
:status: ruled
:verify: required
:tags: drive_dates
:aliases: XL-16

**Each file's date is its last write**, but for the PIN's and the address's files ({need}`RUL-pin_address_file_dates`) and a
battery log with no time ({need}`RUL-battery_file_date_no_time`).
:::

:::{rul} The files' dates are in UTC
:id: RUL-file_dates_in_utc
:status: ruled
:verify: required
:tags: drive_dates
:aliases: XL-16

The files' dates are in UTC, as the names are.
:::

:::{rul} A track file is made at its first fix
:id: RUL-track_file_made_first_fix
:status: ruled
:verify: required
:tags: drive_dates
:aliases: XL-16

By its dates a track file is made at its first fix, in both folders.
:::

:::{rul} A track file is written at its last fix
:id: RUL-track_file_written_last_fix
:status: ruled
:verify: required
:tags: drive_dates
:aliases: XL-16

By its dates a track file is written at its last fix, in both folders.
:::

:::{rul} A folder has the date of its newest track file's last fix
:id: RUL-folder_date_newest_track
:status: ruled
:verify: required
:tags: drive_dates
:aliases: XL-16

A folder has the date of the newest track file's last fix, as made and as written; with no track file, 1980-01-01.
:::

:::{rul} `X1_battery.csv` is written at its newest line that has a time
:id: RUL-battery_file_date
:status: ruled
:verify: required
:tags: drive_dates
:aliases: XL-16

The date of `X1_battery.csv` is that of its newest line that has a time.
:::

:::{rul} While no line has a time, `X1_battery.csv` is of 1980-01-01
:id: RUL-battery_file_date_no_time
:status: ruled
:verify: required
:tags: drive_dates
:aliases: XL-16

While no line of it has a time, the date of `X1_battery.csv` is 1980-01-01.
:::

:::{rul} The PIN's and the address's files are of 1980-01-01
:id: RUL-pin_address_file_dates
:status: ruled
:verify: required
:tags: drive_dates
:aliases: XL-16

The date of the PIN's file ({need}`RUL-pin_file`) and of the address's ({need}`RUL-address_file`) is 1980-01-01.
:::

### What was there at the plug-in

```{needtable}
:tags: drive_at_plug_in
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The drive shows the files as they were at plug-in
:id: RUL-drive_files_at_plug_in
:status: ruled
:verify: required
:tags: drive_at_plug_in
:aliases: XL-17

The drive shows the files as they were at plug-in; shown again after a new PIN ({need}`RUL-pin_new_drive_shown_again`) or a
load ({need}`RUL-load_drive_shown_again`), as they were then.
:::

:::{rul} Logging goes on while the drive shows the files
:id: RUL-logging_goes_on_plugged_in
:status: ruled
:verify: device
:tags: drive_at_plug_in
:aliases: XL-17

Logging goes on while the drive shows the files as they were at plug-in.
:::

:::{con} Plugging in again shows the rest
:id: CON-plugging_again_shows_rest
:status: ruled
:tags: drive_at_plug_in
:aliases: XL-17
:follows_from: RUL-drive_files_at_plug_in, RUL-logging_goes_on_plugged_in, RUL-page_written_at_plug_in

Plugging in again shows the rest.
:::

:::{rul} The battery log's dates too are as they were at plug-in
:id: RUL-battery_file_dates_at_plug_in
:status: ruled
:verify: required
:tags: drive_at_plug_in
:aliases: XL-17

The battery log's dates too are as they were at plug-in, or when the drive was last shown again
({need}`RUL-drive_files_at_plug_in`): a clock setting that comes later shows the next time the drive is shown.
:::

:::{rul} At most the newest 1000 track files are shown
:id: RUL-drive_newest_1000
:status: ruled
:verify: required
:tags: drive_at_plug_in
:aliases: XL-18

At most the newest 1000 track files are shown.
:::

:::{rul} The drive has room for every fix a full flash can hold
:id: RUL-drive_holds_a_full_flash
:status: ruled
:verify: none
:omit_reason: a compile-time assertion in drive.cpp holds the arithmetic; no run of the tests could fill a flash at 254 fixes a page
:tags: drive_at_plug_in

The drive's volume, 200 000 clusters of 16 KB (3.28 GB), has room for both files of every fix the flash can hold at its
densest — 254 fixes a page, 3.16 GB — so no file is left out for want of room on the drive.
:::

### The serial port

```{needtable}
:tags: serial_port
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The serial port takes commands, each a whole line
:id: RUL-serial_whole_line
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

The serial port beside the drive takes commands, each a whole line, acted on at its end.
:::

:::{rul} A command is acted on only when the line is exactly that
:id: RUL-serial_exact_line
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

A command on the serial port is acted on only when the line is exactly that.
:::

:::{rul} `i` shows the state of the parts and counts
:id: RUL-serial_i_state
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

`i` on the serial port: the state of the parts and counts.
:::

:::{rul} `i` shows no position
:id: RUL-serial_i_no_position
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

`i` shows no position: it is the state of the parts and counts. That is no secret kept from the cable, over which the tracks
themselves go ({need}`RUL-serial_pair_answers`).
:::

:::{rul} `E` forgets the orbit files
:id: RUL-serial_e_forgets_orbits
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

`E` on the serial port: the orbit files forgotten, with Bluetooth off; otherwise they stay, and the answer says so.
:::

:::{rul} `L<lines> <CRC-32>` begins a battery log to load
:id: RUL-serial_load_command
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19, XL-41

`L<lines> <CRC-32>`, as one line on the serial port: a battery log to load ({need}`RUL-load_lines_as_hex`), to try the
sync, and the table worked out from it, with a known log.
:::

:::{rul} `C<hundredths>` sets the battery cycles
:id: RUL-serial_sets_cycles
:status: ruled
:verify: required
:tags: serial_port
:aliases: XL-19

`C<hundredths>` on the serial port: the battery cycles set to that, for an X1 whose battery was used before this
firmware counted.
:::

:::{rul} The hundredths of `C` are 1 to 6 digits
:id: RUL-serial_cycles_digits
:status: ruled
:verify: required
:tags: serial_port
:aliases: XL-19

The hundredths of `C<hundredths>` are 1 to 6 digits; `C131` is 1.31.
:::

:::{rul} The cycles set by `C` are written at once
:id: RUL-serial_cycles_written_at_once
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

The battery cycles set by `C<hundredths>` are written at once.
:::

:::{rul} `C` keeps the last charge
:id: RUL-serial_cycles_keep_last_charge
:status: ruled
:verify: required
:tags: serial_port
:aliases: XL-19

When `C<hundredths>` sets the battery cycles, the last charge is kept.
:::

:::{rul} A line `$PAIR…` is passed to the receiver
:id: RUL-serial_pair_passed_on
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

A line `$PAIR…` (no checksum) of 79 characters at most on the serial port is passed to the receiver, while the receiver is on; with it off, the
answer says the line was not sent.
:::

:::{rul} The receiver's `$PAIR` answers are shown as they come
:id: RUL-serial_pair_answers
:status: ruled
:verify: required
:tags: serial_port
:aliases: XL-19

The receiver's `$PAIR` answers to such a line are shown as they come, for 10 s, and with them any other `$PAIR` line it sends
in that time, each without its checksum and cut at 95 characters: a position among them when the line asked for one
(whoever holds the cable holds the receiver too).
:::

:::{rul} Anything else on the serial port is ignored
:id: RUL-serial_else_ignored
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

Anything else on the serial port is ignored, but for a line that begins with `$` and is longer than 79 characters or not text:
it is answered as not sent.
:::

:::{rul} The serial port is read so many characters a turn
:id: RUL-serial_bounded_a_turn
:status: ruled
:verify: device
:tags: serial_port

The serial port is read 512 characters a turn of the loop at most, so a computer that sends without a pause holds nothing
else up.
:::

:::{rul} A computer that does not read holds the X1 up for 1 s at most
:id: RUL-serial_holds_up_1_s
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

A computer that does not read the serial port holds the X1 up for 1 s at most.
:::

:::{rul} The text a computer does not read is dropped
:id: RUL-serial_unread_dropped
:status: ruled
:verify: device
:tags: serial_port
:aliases: XL-19

When a computer does not read the serial port, the rest of the text, after that 1 s at most, is dropped.
:::

### A battery log loaded over USB

```{needtable}
:tags: log_load
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Each line of a battery log to load is 16 hex digits
:id: RUL-load_lines_as_hex
:status: ruled
:verify: required
:tags: log_load
:aliases: XL-41

After the line that begins the load ({need}`RUL-serial_load_command`), each line of the battery log comes as 16 hex digits.
:::

:::{rul} A battery log is loaded only on the cable, the logger and Bluetooth off
:id: RUL-load_only_logger_off
:status: ruled
:verify: device
:tags: log_load
:aliases: XL-41

A battery log is loaded only on the cable with the logger and Bluetooth off.
:::

:::{rul} A load is of 4000 lines at most
:id: RUL-load_4000_lines
:status: ruled
:verify: required
:tags: log_load
:aliases: XL-41

A battery log to load has 4000 lines at most.
:::

:::{rul} All lines of a load are taken into RAM and checked first
:id: RUL-load_checked_first
:status: ruled
:verify: device
:tags: log_load
:aliases: XL-41

All lines of a load are taken into RAM and checked first.
:::

:::{rul} What is checked in a load
:id: RUL-load_checks
:status: ruled
:verify: required
:tags: log_load
:aliases: XL-41

Checked in a load: each line's CRC-8, the count, the CRC-32, a boot line first, the boots' numbers rising, a boot's seconds
never going back, every reading marked "loaded" ({need}`RUL-load_lines_marked`).
:::

:::{rul} One wrong line refuses the load and changes nothing
:id: RUL-load_wrong_line_refuses
:status: ruled
:verify: device
:tags: log_load
:aliases: XL-41

**One wrong line refuses the load and changes nothing.**
:::

:::{rul} A battery log loaded replaces the whole log
:id: RUL-load_replaces_log
:status: ruled
:verify: required
:tags: log_load
:aliases: XL-41

Checked, the load **replaces the whole log**. 🛑 It erases the log there was.
:::

:::{rul} After a load the drive is taken away for 5 s
:id: RUL-load_drive_shown_again
:status: ruled
:verify: device
:tags: log_load
:aliases: XL-41

After a load the drive is taken away for 5 s and shown again with the new log's file.
:::

:::{rul} A loaded log has a new id
:id: RUL-load_new_id
:status: ruled
:verify: required
:tags: log_load
:aliases: XL-41

The log that a load puts in the place of the old one has a new id.
:::

:::{rul} A load is written by the code that writes live lines
:id: RUL-load_written_as_live
:status: ruled
:verify: none
:omit_reason: how the code is built: BatteryLog::replace and the live lines both call BatteryLog::put; seen by reading it (what it writes is tested, test_core.cpp:1243)
:tags: log_load
:aliases: XL-41

A load is written by the code that writes live lines.
:::

:::{rul} After a load the X1 starts a new boot line
:id: RUL-load_new_boot_line
:status: ruled
:verify: required
:tags: log_load
:aliases: XL-41

After a load the X1 starts a new boot line, numbered after the last loaded one.
:::

:::{rul} Loaded readings carry the mark "loaded"
:id: RUL-load_lines_marked
:status: ruled
:verify: required
:tags: log_load
:aliases: XL-41

Loaded readings carry the mark "loaded"; boot and anchor lines have no place for it. The X1 does not set the mark: a reading
that comes without it refuses the load ({need}`RUL-load_checks`).
:::

### The PIN's and the address's files

```{needtable}
:tags: name_files
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The Bluetooth pairing PIN is shown as an empty file's name
:id: RUL-pin_file
:status: ruled
:verify: required
:tags: name_files
:aliases: XL-26

Beside the other files in the drive's root, an empty file whose name is the Bluetooth pairing PIN, `X1_PIN_`, its six
digits and `.txt`.
:::

:::{con} The PIN's file takes no flash
:id: CON-pin_file_no_flash
:status: ruled
:tags: name_files
:aliases: XL-26
:follows_from: RUL-pin_file, RUL-pin_in_ram_only, RUL-drive_made_up_as_read

The PIN's file takes no flash.
:::

:::{rul} The PIN is in RAM only
:id: RUL-pin_in_ram_only
:status: ruled
:verify: none
:omit_reason: what the code does not do: push.cpp keeps the PIN in two variables and writes it nowhere; seen by reading it (its effect, a new PIN at each start, is RUL-pin_new_at_every_start)
:tags: name_files
:aliases: XL-26

The PIN is in RAM only.
:::

:::{rul} The PIN is drawn anew at every start of the controller
:id: RUL-pin_new_at_every_start
:status: ruled
:verify: device
:tags: name_files
:aliases: XL-26

The PIN is drawn anew at every start of the controller — so after a switch-off too, once the X1 has gone to its deepest sleep:
not while it stays on the cable, nor when it is switched on again before.
:::

:::{rul} The PIN is drawn anew after every pairing tried
:id: RUL-pin_new_after_pairing
:status: ruled
:verify: device
:tags: name_files
:aliases: XL-26

The PIN is drawn anew after every pairing tried, done or failed: who listens to a pairing, or guesses at one, learns of that
PIN, so each serves once. A pairing that fails is hung up on, and so is a second asking on the same link: the PIN is drawn
anew as that link ends, so no PIN can be tried twice.
:::

:::{rul} Plugged in, a new PIN takes the drive away for 5 s
:id: RUL-pin_new_drive_shown_again
:status: ruled
:verify: device
:tags: name_files
:aliases: XL-26

Plugged in when the PIN is drawn anew, the drive is taken away for 5 s and shown again with the new one's file.
:::

:::{rul} The X1's Bluetooth address is shown as an empty file's name
:id: RUL-address_file
:status: ruled
:verify: required
:tags: name_files
:aliases: XL-42

Beside the PIN's file, one whose name is the X1's **Bluetooth address**, `X1_MAC_xx-xx-xx-xx-xx-xx.txt`, empty too.
:::

:::{con} Every file in the root begins with `X1_`
:id: CON-root_files_begin_x1
:status: ruled
:tags: name_files
:aliases: XL-42
:follows_from: RUL-battery_file, RUL-pin_file, RUL-address_file

Every file in the root begins with `X1_`, so that they sort together.
:::

:::{con} The address matches the drive to the X1's records in the app
:id: CON-address_matches_app_records
:status: ruled
:tags: name_files
:aliases: XL-42
:follows_from: RUL-address_file, RUL-own_known_by_address, RUL-app_log_export_address

Fixed in the chip, the Bluetooth address matches the drive to the X1's records in the app and its export (`app.md`
{need}`RUL-own_known_by_address`).
:::

:::{rul} `i` shows the Bluetooth address
:id: RUL-serial_i_address
:status: ruled
:verify: device
:tags: name_files
:aliases: XL-42

`i` shows the X1's Bluetooth address ({need}`RUL-serial_i_state`).
:::

## 7. The flash

```{needtable}
:tags: flash
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The flash is 8 MB in 4 KB sectors
:id: RUL-flash_4_kb_sectors
:status: ruled
:verify: none
:omit_reason: a fact of the hardware, the flash chip's size and its erase unit (in the code only the constants of flash.h:10-12)
:tags: flash

The flash is 8 MB in 4 KB sectors.
:::

:::{rul} Sectors 0–15 are the battery log, one journal
:id: RUL-battery_log_sectors
:status: ruled
:verify: required
:tags: flash
:aliases: XL-19a

Sectors 0–15 are the battery log: one journal of 16 sectors.
:::

:::{rul} Sectors 16–2047 are a ring for the tracks
:id: RUL-track_ring_sectors
:status: ruled
:verify: required
:tags: flash

Sectors 16–2047 are a ring for the tracks.
:::

### The battery log's lines

```{needtable}
:tags: log_line
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} When the battery log is full its oldest 4 KB go
:id: RUL-battery_log_oldest_4_kb_go
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

When the battery log is full its oldest 4 KB go.
:::

:::{rul} A line of the battery log is 8 bytes
:id: RUL-log_line_8_bytes
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

A line of the battery log is 8 bytes: type (4 bits), A (22), B (30), CRC-8 (8).
:::

:::{rul} Type none: a place that cannot be read
:id: RUL-log_line_none
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

A line of type none, A 0 and B 0, is a place that cannot be read, as the X1 tells it to the phone.
:::

:::{rul} A line of type none is never written
:id: RUL-log_line_none_never_written
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

A line of type none is never written.
:::

:::{rul} Type boot: the boot's number and UTC
:id: RUL-log_line_boot
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

A line of type boot has in A the boot's number, in B UTC, seconds since 2026-01-01.
:::

:::{rul} A boot line's UTC is all ones if not trusted
:id: RUL-log_line_boot_no_utc
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

The UTC of a boot line is all ones if not trusted.
:::

:::{rul} Type anchor: seconds since the boot and UTC
:id: RUL-log_line_anchor
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

A line of type anchor has in A the seconds since the boot, in B UTC, the same as a boot line's: seconds since 2026-01-01.
:::

:::{rul} Type reading: seconds since the boot, the voltage, the temperature and the state
:id: RUL-log_line_reading
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

A line of type reading has in A the seconds since the boot, in B millivolts (13 bits), temperature to 0.1 °C (10), logger
on, plugged in, charging, one minute after unplugging, loaded ({need}`RUL-load_lines_marked`); 2 spare.
:::

:::{rul} A reading without a temperature has all ones in its place
:id: RUL-log_line_no_temperature
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

The temperature of a reading line is all ones when there is none.
:::

:::{rul} Every line has a position that only grows until the log is emptied
:id: RUL-log_line_position
:status: ruled
:verify: required
:tags: log_line
:aliases: XL-19a

Every line of the battery log has a **position** that only grows until the log is emptied ({need}`RUL-battery_log_id`).
:::

:::{rul} The battery log has an id drawn at random each time it is emptied
:id: RUL-battery_log_id
:status: ruled
:verify: device
:tags: log_line
:aliases: XL-19a

The battery log has an **id** drawn at random each time it is emptied.
:::

:::{con} The X1 knows from the phone's header what the app lacks
:id: CON-log_what_the_app_lacks
:status: ruled
:tags: log_line
:aliases: XL-19a
:follows_from: RUL-log_line_position, RUL-battery_log_id, RUL-msg_01_log_held

With both, the position ({need}`RUL-log_line_position`) and the id ({need}`RUL-battery_log_id`), the X1 knows from the
phone's header what the app lacks ({need}`RUL-app_log_lines_lacked`).
:::

:::{con} How much the battery log holds
:id: CON-battery_log_capacity
:status: ruled
:tags: log_line
:follows_from: RUL-battery_log_sectors, RUL-log_line_8_bytes, RUL-log_line_temperature

The battery log holds about 8000 lines, some 33 days of all-day logging.
:::

### A track sector

```{needtable}
:tags: track_sector
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A track sector begins with a 32-byte header
:id: RUL-track_sector_header
:status: ruled
:verify: required
:tags: track_sector
:aliases: XL-20

A track sector begins with a 32-byte header: a mark and the format's version, its number in the ring's sequence, the file's id,
the index of its first fix, the file's day and first second, the geoid separation, what the fixes carry, CRC-16; and 4 bytes the
CRC-16 leaves out.
:::

:::{rul} The header's 4 bytes outside the CRC-16: the second of the file's last fix
:id: RUL-header_last_fix_second
:status: ruled
:verify: required
:tags: track_sector
:aliases: XL-20

The 4 bytes of the header that the CRC-16 leaves out are the second of the file's last fix with a CRC-8.
:::

:::{rul} The last fix's second is written when the file ends
:id: RUL-last_fix_second_at_file_end
:status: ruled
:verify: required
:tags: track_sector
:aliases: XL-20

The second of the file's last fix is written into the file's last sector when the file ends.
:::

:::{rul} A file ended by a reset or a power loss gets its last fix's second at the next plug-in
:id: RUL-last_fix_second_at_plug_in
:status: ruled
:verify: required
:tags: track_sector
:aliases: XL-20

When a reset or a power loss ended the file, the second of its last fix is written at the next plug-in, from its last fix
read.
:::

:::{rul} After the header, a first page of 224 bytes, then 15 of 256
:id: RUL-track_sector_pages
:status: ruled
:verify: required
:tags: track_sector
:aliases: XL-20

After the header a track sector holds pages: the first 224 bytes, then 15 of 256.
:::

:::{rul} A page holds up to 254 fixes
:id: RUL-page_254_fixes
:status: ruled
:verify: required
:tags: track_sector
:aliases: XL-20

A page holds up to 254 fixes.
:::

:::{rul} A page holds a CRC-16
:id: RUL-page_crc_16
:status: ruled
:verify: required
:tags: track_sector
:aliases: XL-20

A page holds a CRC-16.
:::

### The coding of the fixes

```{needtable}
:tags: fix_coding
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} One coder runs on from page to page and starts afresh only with each sector
:id: RUL-coder_afresh_each_sector
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

The fixes go through one coder that runs on from page to page and starts afresh only with each sector.
:::

:::{rul} A whole fix, then each second as its changes
:id: RUL-whole_fix_then_changes
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

The coder writes a whole fix, then each second as its changes.
:::

:::{rul} Every field is coded by its change, with adaptive probabilities
:id: RUL-field_coded_by_change
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

Every field but the fix's quality ({need}`RUL-change_too_large_whole_fix`) is coded by whether it changed, its sign, its size
and its top bits, each with a probability that follows what came before (an adaptive binary range coder); the bits below those
go as they are.
:::

:::{rul} Moving, the position is predicted from its last two
:id: RUL-position_predicted_moving
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

The position is predicted from its last two while moving.
:::

:::{rul} A missing second is a whole fix
:id: RUL-missing_second_whole_fix
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

A missing second is a whole fix.
:::

:::{rul} What a change cannot carry is a whole fix
:id: RUL-change_too_large_whole_fix
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

What a change cannot carry is a whole fix: a change too large, another quality of the fix, an error estimate or a pressure that
appears or goes.
:::

:::{rul} The coding is lossless: nothing is rounded
:id: RUL-coding_lossless
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

The coding is lossless. Nothing is rounded beyond the steps the figures are kept to ({need}`RUL-position_resolution`,
{need}`RUL-height_resolution`, {need}`RUL-speed_resolution`, {need}`RUL-course_resolution`, {need}`RUL-pressure_resolution`; the error estimate and the
geoid separation to 0.1 m, the HDOP to 0.01).
:::

:::{rul} Positions are kept to 1e-5 minute
:id: RUL-position_resolution
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

Positions are kept to 1e-5 minute (2 cm).
:::

:::{rul} Heights are kept to 0.1 m
:id: RUL-height_resolution
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

Heights are kept to 0.1 m.
:::

:::{rul} Speed is kept to 0.01 knot
:id: RUL-speed_resolution
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

Speed is kept to 0.01 knot.
:::

:::{rul} Course is kept to 0.1°
:id: RUL-course_resolution
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

Course is kept to 0.1°.
:::

:::{rul} Pressure is kept to 0.25 Pa
:id: RUL-pressure_resolution
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

Pressure is kept to 0.25 Pa.
:::

:::{rul} The geoid separation is its sector's first fix's
:id: RUL-geoid_of_first_fix
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

The geoid separation is its sector's first fix's.
:::

:::{rul} On the drive every fix of a sector repeats its geoid separation
:id: RUL-geoid_repeated_on_drive
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

On the drive every fix of a sector repeats the sector's geoid separation.
:::

:::{rul} The height is each fix's own
:id: RUL-height_each_fix_own
:status: ruled
:verify: required
:tags: fix_coding
:aliases: XL-20

The height is each fix's own.
:::

:::{con} How far off a sector's one geoid separation is
:id: CON-geoid_separation_off
:status: ruled
:tags: fix_coding
:follows_from: RUL-geoid_of_first_fix, RUL-geoid_repeated_on_drive

The geoid separation that every fix of a sector repeats is a few decimetres off at most over a sector driven fast.
:::

### Writing the pages

```{needtable}
:tags: page_write
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A page is built in RAM and written whole
:id: RUL-page_built_in_ram
:status: ruled
:verify: required
:tags: page_write
:aliases: XL-21

A page is built in RAM and written whole.
:::

:::{rul} A page is written when it is full
:id: RUL-page_written_when_full
:status: ruled
:verify: required
:tags: page_write
:aliases: XL-21

A page is written when it is full.
:::

:::{rul} A page is written when the file closes
:id: RUL-page_written_at_file_close
:status: ruled
:verify: required
:tags: page_write
:aliases: XL-21

A page is written when the file closes (switch-off, a new day, a battery run empty, {need}`RUL-new_file_clock_set_back`).
:::

:::{rul} A page is written when the drive is shown
:id: RUL-page_written_at_plug_in
:status: ruled
:verify: required
:tags: page_write
:aliases: XL-21

A page is written when the drive is shown (plug-in, {need}`RUL-drive_files_at_plug_in`).
:::

:::{rul} A page is read only after the ones before it in its sector
:id: RUL-page_read_in_order
:status: ruled
:verify: required
:tags: page_write
:aliases: XL-21

A page is read only after the ones before it in its sector.
:::

:::{con} What a damaged page costs
:id: CON-damaged_page_cost
:status: ruled
:tags: page_write
:follows_from: RUL-page_read_in_order, RUL-coder_afresh_each_sector, RUL-track_sector_pages

Damage to a page costs that page and the rest of its sector (4 KB: ~11 min driving, ~50 min lying still).
:::

:::{rul} What was written is read back and compared
:id: RUL-written_then_compared
:status: ruled
:verify: device
:tags: page_write
:aliases: XL-22

What was written is read back and compared.
:::

:::{rul} A restart of the controller keeps the page
:id: RUL-restart_keeps_page
:status: ruled
:verify: required
:tags: page_write
:aliases: XL-22

A restart of the controller (the watchdog, a hang) keeps the page: it is written at the start.
:::

:::{rul} A page cut off before its end never passes
:id: RUL-cut_page_never_passes
:status: ruled
:verify: required
:tags: page_write
:aliases: XL-22

A page cut off before its end never passes: its CRC is never `FF FF`.
:::

:::{con} What a power loss costs
:id: CON-power_loss_cost
:status: ruled
:tags: page_write
:follows_from: RUL-page_built_in_ram, RUL-page_written_when_full, RUL-track_sector_pages

Power lost at once costs the page in RAM and at most the page
being written — ~40 s driving, ~85 s standing, ~3 min lying still (for the room it gives).
:::

### The pushed orbit files

```{needtable}
:tags: orbit_files
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The pushed orbit files are kept in the controller's own flash
:id: RUL-orbits_in_controller_flash
:status: ruled
:verify: device
:tags: orbit_files
:aliases: XL-28

The orbit files the phone pushes (`app.md`) are kept in the **controller's own flash**, never on the 8 MB.
:::

:::{rul} Two fixed slots of 180 KB hold the orbit files
:id: RUL-orbit_slots
:status: ruled
:verify: required
:tags: orbit_files
:aliases: XL-28

The orbit files have two fixed slots of 180 KB each, in the unused room above the program: a header's page of 4 KB, then room for
GPS + GLONASS (64 KB), Galileo (64 KB) and BDS (48 KB).
:::

:::{rul} A push writes the slot not in use
:id: RUL-push_writes_unused_slot
:status: ruled
:verify: required
:tags: orbit_files
:aliases: XL-28

A push writes the slot not in use.
:::

:::{rul} The X1 turns to the pushed slot only when every file is whole and right
:id: RUL-slot_used_when_whole
:status: ruled
:verify: required
:tags: orbit_files
:aliases: XL-28

The X1 turns to the slot a push wrote only when every file is whole and its checksum right.
:::

:::{rul} The orbit files' checksums are of what the flash reads back
:id: RUL-orbit_files_read_back
:status: ruled
:verify: required
:tags: orbit_files
:aliases: XL-28

Each file of the slot is read back from the flash against its CRC-32 — the pushed files and the ones copied over alike.
:::

:::{con} When a file is not whole and right, the set the X1 had stays in use
:id: CON-old_set_stays
:status: ruled
:tags: orbit_files
:aliases: XL-28
:follows_from: RUL-slot_used_when_whole, RUL-push_writes_unused_slot

When not every file is whole and its checksum right, the set the X1 had stays in use.
:::

:::{con} A push never runs out of room
:id: CON-push_never_out_of_room
:status: ruled
:tags: orbit_files
:aliases: XL-28
:follows_from: RUL-orbit_slots, RUL-push_writes_unused_slot, RUL-orbit_file_too_large

With its fixed slots ({need}`RUL-orbit_slots`), a push never runs out of room.
:::

:::{con} A push never takes room from the tracks
:id: CON-push_spares_track_room
:status: ruled
:tags: orbit_files
:aliases: XL-28
:follows_from: RUL-orbits_in_controller_flash, RUL-track_ring_sectors

With the orbit files in the controller's own flash ({need}`RUL-orbits_in_controller_flash`), a push never takes room from
the tracks.
:::

:::{rul} A file larger than its room in the slot is refused
:id: RUL-orbit_file_too_large
:status: ruled
:verify: required
:tags: orbit_files
:aliases: XL-28

A file larger than its room in the slot ({need}`RUL-orbit_slots`) is refused (a push with errors, {need}`RUL-push_with_errors_red`).
:::

:::{rul} A pushed file is stored only when it is not the one held, nor older
:id: RUL-only_newer_set_stored
:status: ruled
:verify: required
:tags: orbit_files
:aliases: XL-28

A file of a set is stored only when newer than the one held — its first hour later, or the same with another CRC-32 — or
when none is held.
:::

### The receiver's flow control

```{needtable}
:tags: flow_control
:columns: id;title
:style: table
:sort: lineno
```

**The receiver's flow control**, on as it leaves the factory, would take two of the byte values out of the orbits' binary messages.

:::{rul} At every start of the receiver, but for its time alone, its flow control is asked for
:id: RUL-flow_control_asked
:status: ruled
:verify: device
:tags: flow_control
:aliases: XL-29a

At every start of the receiver, once it is awake, its flow control is asked for (`$PAIR867`), but not when it is woken for
its time alone ({need}`RUL-receiver_woken_for_time`).
:::

:::{rul} The receiver's flow control, when on, is switched off
:id: RUL-flow_control_switched_off
:status: ruled
:verify: required
:tags: flow_control
:aliases: XL-29a

When the receiver's flow control is on, it is switched off (`$PAIR866,0,0,0`), which the receiver keeps.
:::

:::{rul} Its flow control switched off, the receiver is started once more
:id: RUL-flow_control_restart
:status: ruled
:verify: required
:tags: flow_control
:aliases: XL-29a

Its flow control switched off, the receiver is started once more, as it takes the change up only then.
:::

:::{rul} The flow control is switched off once at most in a start of the controller
:id: RUL-flow_control_once_a_start
:status: ruled
:verify: required
:tags: flow_control
:aliases: XL-29a

The flow control is switched off, and the receiver started once more for it, once at most in a start of the controller,
whatever the receiver answers after.
:::

### The orbits in the receiver's own flash

```{needtable}
:tags: flash_epo
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The set held goes on into the receiver's own flash (Flash EPO)
:id: RUL-set_into_receiver_flash
:status: ruled
:verify: required
:tags: flash_epo
:aliases: XL-29

The set held goes on into the **receiver's own flash** (Flash EPO).
:::

:::{rul} In the receiver's flash the orbits last across switch-offs, for 3 or 7 days
:id: RUL-receiver_flash_orbit_days
:status: ruled
:verify: device
:tags: flash_epo
:aliases: XL-29

In the receiver's own flash the set lasts across switch-offs with no phone near: GPS and GLONASS 3 days, Galileo 7, BDS 3.
:::

:::{rul} A run into the receiver's flash comes at every switch-on
:id: RUL-orbit_run_at_start
:status: ruled
:verify: device
:tags: flash_epo
:aliases: XL-29

A run into the receiver's flash comes at every switch-on, and when the logger goes on after the watchdog's reset
({need}`RUL-logging_after_watchdog`).
:::

:::{rul} A run into the receiver's flash comes after every push while the X1 is on
:id: RUL-orbit_run_after_push
:status: ruled
:verify: device
:tags: flash_epo
:aliases: XL-29

A run into the receiver's flash comes after every push while the X1 is on; after a push with the X1 off it comes at the next
switch-on ({need}`RUL-orbit_run_at_start`).
:::

:::{rul} The run waits until the receiver has been free for 30 s
:id: RUL-orbit_run_waits_30_s
:status: ruled
:verify: required
:tags: flash_epo
:aliases: XL-29

The run begins once the receiver has been set up, no push window is open and no Host EPO is being given, for 30 s.
:::

:::{rul} The run checks that the receiver's flow control is off
:id: RUL-orbit_run_checks_flow_control
:status: ruled
:verify: required
:tags: flash_epo
:aliases: XL-29

In the run the receiver's flow control is checked off (`$PAIR867`).
:::

:::{rul} The run asks the receiver what it holds
:id: RUL-orbit_run_asks_what_is_held
:status: ruled
:verify: required
:tags: flash_epo
:aliases: XL-29

In the run the receiver is asked what it holds (`$PAIR470`).
:::

:::{rul} A system is written when the receiver holds none of it
:id: RUL-system_written_when_none
:status: ruled
:verify: required
:tags: flash_epo
:aliases: XL-29

A system is written when the receiver holds none.
:::

:::{rul} A system is written when the receiver's sets are a day older
:id: RUL-system_written_when_day_older
:status: ruled
:verify: required
:tags: flash_epo
:aliases: XL-29

A system is written when the receiver holds sets a day older.
:::

:::{rul} A system is written when the receiver holds fewer sets than the file
:id: RUL-system_written_when_fewer_sets
:status: ruled
:verify: required
:tags: flash_epo
:aliases: XL-29

A system is written when the receiver holds fewer sets than the file, which does not start earlier (a write cut short).
:::

:::{con} Complete sets are rewritten at most once for each day the files move on
:id: CON-orbits_rewritten_once_a_day
:status: ruled
:tags: flash_epo
:aliases: XL-29
:follows_from: RUL-system_written_when_day_older, RUL-system_written_when_none, RUL-system_written_when_fewer_sets

Complete sets are rewritten at most once for each day the files move on: only when the file held begins 24 h or more after
them ({need}`RUL-system_written_when_day_older`).
:::

:::{con} Complete sets are rewritten only with newer files
:id: CON-orbits_rewritten_when_newer
:status: ruled
:tags: flash_epo
:aliases: XL-29
:follows_from: RUL-system_written_when_day_older, RUL-system_written_when_none, RUL-system_written_when_fewer_sets

Complete sets are rewritten only with newer files.
:::

:::{rul} Nothing is erased first
:id: RUL-orbit_no_erase_first
:status: ruled
:verify: required
:tags: flash_epo
:aliases: XL-29

No erase first: a system's session replaces its orbits (`../docs/hardware.md`).
:::

### The messages of a run into the receiver's flash

```{needtable}
:tags: orbit_run
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Each binary message waits for its acknowledgement
:id: RUL-orbit_message_acknowledged
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

Each binary message waits for its acknowledgement.
:::

:::{rul} A start waits 15 s at most for its acknowledgement
:id: RUL-orbit_start_waits_15_s
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

A start waits 15 s at most for its acknowledgement.
:::

:::{rul} A record waits 1 s at most for its acknowledgement
:id: RUL-orbit_record_waits_1_s
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

A record waits 1 s at most for its acknowledgement.
:::

:::{rul} An end waits 3 s at most for its acknowledgement
:id: RUL-orbit_end_waits_3_s
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

An end waits 3 s at most for its acknowledgement.
:::

:::{rul} An interrupted set is ended with its end message
:id: RUL-interrupted_set_ended
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

A push window, Host EPO being given, a restart of the receiver, the switch-off, a start or a record left unacknowledged, or
a file that cannot be read on, ends the set begun with its end message (it then shows as fewer sets and goes in again).
:::

:::{rul} An interruption sends the run back to waiting, but for the switch-off and an unreadable file
:id: RUL-interrupted_run_waits_again
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

A push window, Host EPO being given, a restart of the receiver, or a start or a record left unacknowledged — not the
switch-off, nor a file that cannot be read on, which stop the run — sends the run back to waiting.
:::

:::{rul} The run goes back to waiting twice at most, then stops
:id: RUL-orbit_run_twice_at_most
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

The run goes back to waiting twice at most; after that it stops. A push that comes during the run starts the count anew.
:::

:::{rul} A whole set's end left unacknowledged stops the run
:id: RUL-unacknowledged_end_stops_run
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

A whole set's end left unacknowledged stops the run.
:::

:::{rul} A system the file held has no records for is never begun
:id: RUL-system_without_records
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

A system the file held has no records for is never begun: a start alone clears what the receiver holds of it.
:::

:::{rul} At the end of a run that wrote, the receiver is asked again
:id: RUL-orbit_run_asks_again
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

At the end of a run that wrote, the receiver is asked again what it holds of the systems written.
:::

:::{rul} The run counts as written only if the receiver holds each set
:id: RUL-orbit_run_counts_as_written
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

The run counts as written only if the receiver holds each set as sent in this run, or as the set now held has it; if that
check was cut short, only if the run, begun again, finds no system left to write.
:::

:::{rul} Only the receiver's acknowledgements and stray 0x04 bytes are taken out of its NMEA
:id: RUL-only_acknowledgements_taken_out
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

Only the receiver's acknowledgements, a broken one up to where it broke, and stray `0x04` bytes ({need}`RUL-stray_byte_costs_no_fix`) are
taken out of its NMEA.
:::

:::{rul} A stray 0x04 before a sentence costs no fix
:id: RUL-stray_byte_costs_no_fix
:status: ruled
:verify: required
:tags: orbit_run
:aliases: XL-29

A stray `0x04` before a sentence (`0x24`, the message's second byte, is `$`) costs no fix.
:::

:::{rul} Navigation goes on throughout the run
:id: RUL-navigation_during_orbit_run
:status: ruled
:verify: device
:tags: orbit_run
:aliases: XL-29

Navigation goes on throughout the run.
:::

:::{rul} `i` shows the last run
:id: RUL-last_orbit_run_shown
:status: ruled
:verify: device
:tags: orbit_run
:aliases: XL-29

`i` shows the last run.
:::

:::{con} How long the orbits take into the receiver's flash
:id: CON-orbit_write_duration
:status: ruled
:tags: orbit_run
:follows_from: RUL-set_into_receiver_flash, RUL-orbit_message_acknowledged

A run that writes all four systems takes ~40 s (1734 messages).
:::

### The receiver's own orbit prediction

```{needtable}
:tags: epoc
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} EPOC, the receiver's own orbit prediction, is switched on at every start
:id: RUL-epoc_on_at_start
:status: ruled
:verify: required
:tags: epoc
:aliases: XL-30

EPOC, the receiver's own orbit prediction, is switched on at every start (`$PAIR496,1`), for a start with no push and no
file still good.
:::

:::{rul} EPOC is set to GPS + Galileo at every start
:id: RUL-epoc_gps_galileo
:status: ruled
:verify: required
:tags: epoc
:aliases: XL-30

EPOC is set to GPS + Galileo at every start (`$PAIR498,3`).
:::

:::{con} Deep sleep keeps EPOC's predictions
:id: CON-epoc_kept_by_deep_sleep
:status: ruled
:tags: epoc
:aliases: XL-30
:follows_from: RUL-off_what_stays_powered

EPOC's predictions are kept by deep sleep ({need}`RUL-off_what_stays_powered`).
:::

:::{rul} EPOC's predictions are saved into the receiver's flash at every switch-off with the receiver set up
:id: RUL-epoc_saved_at_switch_off
:status: ruled
:verify: device
:tags: epoc
:aliases: XL-30

EPOC's predictions are saved into the receiver's flash at every switch-off with the receiver set up (`$PAIR511`, ~0.15 s,
allowed while logging at 1 Hz) against a battery run flat.
:::

### The ring's oldest file, and the watchdog

```{needtable}
:tags: ring_watchdog
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A file is there only while its first sector is
:id: RUL-file_needs_first_sector
:status: ruled
:verify: required
:tags: ring_watchdog
:aliases: XL-23

A file is there only while its first sector is.
:::

:::{rul} The ring takes a file's first sector first
:id: RUL-ring_takes_first_sector_first
:status: ruled
:verify: required
:tags: ring_watchdog
:aliases: XL-23

The ring takes a file's first sector first: so the oldest file goes at once, also across a reset.
:::

:::{con} How many days it holds: lying still, driving and walking
:id: CON-days_the_ring_holds
:status: ruled
:tags: ring_watchdog
:aliases: XL-24
:follows_from: RUL-track_ring_sectors, RUL-track_sector_pages, RUL-field_coded_by_change

It holds about **73 days** without a break lying still (1.3 B/s), **~16 days driving** (6.0 B/s) and
**~20 days walking** (4.9 B/s); at 10 h a day, 2.4 times each.
:::

:::{rul} A watchdog of 60 s runs whenever the controller is awake
:id: RUL-watchdog_60_s
:status: ruled
:verify: device
:tags: ring_watchdog
:aliases: XL-25

A watchdog of 60 s runs whenever the controller is awake, from the first line of the program.
:::

:::{rul} After the watchdog's reset the logger goes on logging, in a new file
:id: RUL-logging_after_watchdog
:status: ruled
:verify: device
:tags: ring_watchdog
:aliases: XL-25

After the watchdog's reset the logger goes on logging, in a new file.
:::

:::{con} A hung X1 can always be brought to the bootloader's drive
:id: CON-hung_x1_to_bootloader
:status: ruled
:tags: ring_watchdog
:aliases: XL-25
:follows_from: RUL-watchdog_60_s, RUL-button_held_at_plug

With the watchdog, a hung X1 can always be brought to the bootloader's drive.
:::

:::{rul} Where the program stood at the watchdog's reset is kept and shown by `i`
:id: RUL-watchdog_place_shown
:status: ruled
:verify: device
:tags: ring_watchdog
:aliases: XL-25

Where the program stood at the watchdog's reset is kept and shown by `i`.
:::

:::{rul} Bluetooth stays off for the start that follows the watchdog's reset
:id: RUL-bluetooth_off_after_watchdog
:status: ruled
:verify: device
:tags: ring_watchdog
:aliases: XL-25

Bluetooth stays off for the start that follows the watchdog's reset, so that it comes up whatever stopped the one before.
:::

## 8. The clock and the morning start

```{needtable}
:tags: clock
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The X1 holds UTC
:id: RUL-holds_utc
:status: ruled
:verify: required
:tags: clock
:aliases: XL-31

The X1 holds UTC.
:::

:::{rul} The X1 logs in UTC
:id: RUL-logs_in_utc
:status: ruled
:verify: required
:tags: clock
:aliases: XL-31

The X1 logs in UTC.
:::

:::{rul} The X1's clock is the RTC chip
:id: RUL-clock_is_rtc_chip
:status: ruled
:verify: none
:omit_reason: A fact of the hardware: which chip keeps the time
:tags: clock
:aliases: XL-31

The X1's clock is the RTC chip (`../docs/hardware.md`, *The hardware*: an Epson RX8900).
:::

:::{rul} The RTC chip is powered by P0.09
:id: RUL-rtc_powered_by_p009
:status: ruled
:verify: none
:omit_reason: A fact of the hardware: which pin powers the chip
:tags: clock
:aliases: XL-31

The RTC chip is powered by P0.09.
:::

:::{rul} A time the RTC chip does not vouch for is never used
:id: RUL-untrusted_time_never_used
:status: ruled
:verify: device
:tags: clock
:aliases: XL-31

A time the RTC chip does not vouch for — its voltage-low flag set, as after a battery run flat — is never used.
:::

:::{rul} The clock is set again after every start of the controller
:id: RUL-clock_set_again_after_start
:status: ruled
:verify: device
:tags: clock
:aliases: XL-31

Every start of the controller loses the clock ({need}`CON-start_loses_the_clock`), so it is set again after every start:
from the receiver at a switch-on ({need}`RUL-clock_from_receiver_before_fix`), and, with a morning start set, by asking
the receiver for it when the X1 stays off ({need}`RUL-receiver_woken_for_time`); with none set the clock stays empty until a
switch-on or a push.
:::

:::{rul} `i` shows the clock
:id: RUL-i_shows_clock
:status: ruled
:verify: device
:tags: clock
:aliases: XL-31

`i` shows the clock.
:::

:::{rul} `i` shows the morning start with its next alarm
:id: RUL-i_shows_morning_start
:status: ruled
:verify: device
:tags: clock
:aliases: XL-31

`i` shows the morning start with its next alarm.
:::

:::{con} Every start of the controller loses the clock
:id: CON-start_loses_the_clock
:status: ruled
:tags: clock
:follows_from: RUL-rtc_powered_by_p009

**Every start of the controller loses the clock** — the bootloader resets every pin, P0.09 with them
(`../docs/hardware.md`, *The hardware*) — a wake from the deepest sleep included; awake, on the charger or logging, the X1 keeps it.
:::

### Setting the clock

```{needtable}
:tags: clock_setting
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} At each switch-on the clock is set first from the receiver's own, before any fix
:id: RUL-clock_from_receiver_before_fix
:status: ruled
:verify: required
:tags: clock_setting
:aliases: XL-32

The clock is set at the least cost, at each switch-on: first **from the receiver's own clock, before any fix**, its first
`$GNRMC` with a date from 2026 on.
:::

The receiver keeps a time it has from the satellites through a switch-off and the deepest sleep.

:::{rul} A receiver that says 1980 is not believed
:id: RUL-receiver_1980_not_believed
:status: ruled
:verify: required
:tags: clock_setting
:aliases: XL-32

A receiver that has lost its time says 1980, and is not believed.
:::

:::{rul} The receiver's clock is not taken once it was given a time in this start of the receiver
:id: RUL-given_time_not_taken_back
:status: ruled
:verify: required
:tags: clock_setting
:aliases: XL-32

The clock is not set from the receiver's own once the X1 or the phone has given the receiver a time in this start of the
receiver: that would be the same time coming back.
:::

:::{rul} At each switch-on the clock is set from the first fix
:id: RUL-clock_from_first_fix
:status: ruled
:verify: device
:tags: clock_setting
:aliases: XL-32

At each switch-on the clock is then set **from the first fix** with a date from 2026 on.
:::

:::{rul} The clock is set again at the first fix of each new UTC day
:id: RUL-clock_set_each_utc_day
:status: ruled
:verify: device
:tags: clock_setting
:aliases: XL-32

The clock is set again at the first fix of each new UTC day.
:::

:::{rul} The clock is set again when more than 5 s from the fixes for 2 s
:id: RUL-clock_set_when_5_s_off
:status: ruled
:verify: device
:tags: clock_setting
:aliases: XL-32

The clock is set again from a fix whenever it has been more than 5 s from the fixes for 2 s.
:::

:::{rul} At each setting of the clock every register of the RTC chip is set, as Epson's manual asks after a power-up
:id: RUL-rtc_registers_all_set
:status: ruled
:verify: required
:tags: clock_setting
:aliases: XL-32

At each setting of the clock every register of the RTC chip is set, as Epson's manual asks after a power-up.
:::

:::{rul} A clock with no time takes that of a push's header
:id: RUL-empty_clock_from_push
:status: ruled
:verify: device
:tags: clock_setting
:aliases: XL-32

A clock with no time takes that of a push's header until a fix comes.
:::

:::{rul} A clock more than 60 s from a push's header takes its time
:id: RUL-clock_60_s_off_from_push
:status: ruled
:verify: device
:tags: clock_setting
:aliases: XL-32

A clock more than 60 s from the time of a push's header takes that time until a fix comes.
:::

:::{rul} A setting from a fix or the receiver's clock that the chip does not take is tried again
:id: RUL-refused_setting_tried_again
:status: ruled
:verify: device
:tags: clock_setting
:aliases: XL-32

A setting from a fix or from the receiver's own clock that the chip does not take is tried again at the next fix or sentence.
:::

### The receiver asked for its time

```{needtable}
:tags: time_ask
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} No press and no plug undoes the morning start while the receiver has its time
:id: RUL-press_or_plug_keeps_morning
:status: ruled
:verify: device
:tags: time_ask
:aliases: XL-32a

**No press and no plug undoes the morning start** while the receiver has its time ({need}`CON-no_time_no_morning_armed`).
:::

:::{rul} Off, a morning start set and the clock empty, the receiver is woken for its time alone
:id: RUL-receiver_woken_for_time
:status: ruled
:verify: device
:tags: time_ask
:aliases: XL-32a

Off, with a morning start set and its clock empty — woken by a press to see the charge, or by the cable with no phone
there — the X1 wakes the receiver for its time alone.
:::

:::{rul} The receiver woken for its time is told to stay awake
:id: RUL-time_ask_stay_awake
:status: ruled
:verify: required
:tags: time_ask
:aliases: XL-32a

Waking the receiver for its time, the X1 tells it to stay awake (`$PAIR382,1`).
:::

:::{rul} The time asked for sets the clock
:id: RUL-time_ask_sets_clock
:status: ruled
:verify: device
:tags: time_ask
:aliases: XL-32a

The first `$GNRMC` with a date from 2026 on of the receiver woken for its time sets the clock.
:::

:::{rul} The time asked for sets the alarm
:id: RUL-time_ask_sets_alarm
:status: ruled
:verify: device
:tags: time_ask
:aliases: XL-32a

The first `$GNRMC` with a date from 2026 on of the receiver woken for its time sets the alarm.
:::

:::{rul} The receiver woken for its time, no position is kept
:id: RUL-time_ask_keeps_no_position
:status: ruled
:verify: device
:tags: time_ask
:aliases: XL-32a

While the receiver is awake for its time alone, no position is kept.
:::

:::{rul} The time told, the receiver goes back to its backup mode
:id: RUL-time_ask_back_to_backup
:status: ruled
:verify: required
:tags: time_ask
:aliases: XL-32a

The receiver woken for its time then goes back to its backup mode (`$PAIR650,0`, a second, its supply off).
:::

:::{rul} The receiver is asked for its time once a start of the controller
:id: RUL-time_ask_once_a_start
:status: ruled
:verify: required
:tags: time_ask
:aliases: XL-32a

The receiver is woken for its time once a start of the controller, before its deepest sleep.
:::

:::{rul} The X1 does not go to its deepest sleep before the receiver has been asked
:id: RUL-time_ask_before_sleep
:status: ruled
:verify: required
:tags: time_ask

Off, with a morning start set, its clock empty and its battery not too empty, the X1 does not go to its deepest sleep before the
receiver has been asked for its time in this start: whatever woke it, a press included, the alarm is armed again if the receiver
has the time. A switch-on in this start counts as asking: the clock is then set from the receiver
({need}`RUL-clock_from_receiver_before_fix`).
:::

:::{rul} The receiver is asked for its time only with nothing else going on
:id: RUL-time_ask_nothing_else_on
:status: ruled
:verify: device
:tags: time_ask
:aliases: XL-32a

The receiver is woken for its time only with nothing else going on: no push window, no button down, no charge's result
waited for, the battery not empty or the cable in.
:::

:::{rul} After 10 s the X1 gives up asking the receiver for its time
:id: RUL-time_ask_gives_up
:status: ruled
:verify: required
:tags: time_ask
:aliases: XL-32a

After 10 s the X1 gives up asking the receiver for its time.
:::

:::{con} With the receiver's time lost too, no morning start is armed until a push or a time from the satellites
:id: CON-no_time_no_morning_armed
:status: ruled
:tags: time_ask
:aliases: XL-32a
:follows_from: RUL-receiver_1980_not_believed, RUL-next_start_worked_out_again, RUL-empty_clock_from_push, RUL-clock_from_first_fix

A receiver that has lost its time too leaves no morning start armed until a push, or until the X1, switched on, has a time
from the satellites: the receiver's own clock ({need}`RUL-clock_from_receiver_before_fix`) or a fix.
:::

The receiver loses its time with a battery run flat and with new firmware, and through its sleep it keeps only a time it
has from the satellites, not one it was given (`$PAIR590`; measured): so after either, the first fix makes the morning
start proof against a press.

### A receiver started without its backup memory

```{needtable}
:tags: receiver_help
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A receiver started without its backup memory is helped by the X1, with no phone
:id: RUL-cold_receiver_helped
:status: ruled
:verify: device
:tags: receiver_help
:aliases: XL-33

A receiver started without its backup memory — the first start after a battery run flat, or after its own restart — is
helped by the X1 itself, with no phone ({need}`RUL-help_waits`).
:::

:::{rul} The help gives the receiver the clock's time
:id: RUL-help_gives_time
:status: ruled
:verify: required
:tags: receiver_help
:aliases: XL-33

The help gives the receiver the clock's time (`$PAIR590`), by the code of a push.
:::

:::{rul} The help gives the receiver the 6-hour set of the orbits
:id: RUL-help_gives_orbits
:status: ruled
:verify: required
:tags: receiver_help
:aliases: XL-33

The help gives the receiver the 6-hour set of the orbits the X1 holds (Host EPO), by the code of a push.
:::

:::{rul} The help gives no position
:id: RUL-help_gives_no_position
:status: ruled
:verify: required
:tags: receiver_help
:aliases: XL-33

The help gives the receiver no position, which the X1 never keeps.
:::

:::{rul} Three `$GNRMC` with no date from 2026 on tell that the backup memory is lost
:id: RUL-lost_memory_told_by_rmc
:status: ruled
:verify: required
:tags: receiver_help
:aliases: XL-33

The receiver tells it itself that it started without its backup memory: three `$GNRMC` in a start with no date from 2026
on.
:::

:::{rul} After the logger's own restart of the receiver, the backup memory is lost at once
:id: RUL-lost_memory_after_restart
:status: ruled
:verify: device
:tags: receiver_help
:aliases: XL-33

After the logger's own restart of the receiver, it counts as started without its backup memory at once.
:::

:::{rul} The help waits for a push window, Host EPO being given and a clock with no time
:id: RUL-help_waits
:status: ruled
:verify: device
:tags: receiver_help
:aliases: XL-33

The help waits while a push window is open, Host EPO is being given or the clock has no time.
:::

:::{rul} The help is dropped when a push gives the time, or once a fix has come
:id: RUL-help_dropped
:status: ruled
:verify: device
:tags: receiver_help
:aliases: XL-33

The help is dropped when a push's header gives the receiver its time, or once a fix has come in this start.
:::

### The morning start

```{needtable}
:tags: morning_start
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The morning start comes from the phone
:id: RUL-morning_start_from_phone
:status: ruled
:verify: required
:tags: morning_start
:aliases: XL-34

The morning start comes from the phone (`app.md` {need}`RUL-msg_01_morning_start`, {need}`RUL-app_morning_checkbox`).
:::

:::{rul} What the morning start holds
:id: RUL-morning_start_content
:status: ruled
:verify: required
:tags: morning_start
:aliases: XL-34

The morning start holds the start time in the phone's local time, its UTC offset when it sent it, the local date of the
last start, and the zone's next clock change — its time and the offset after it.
:::

:::{rul} The morning start is kept in the flash through switch-offs
:id: RUL-morning_start_in_flash
:status: ruled
:verify: device
:tags: morning_start
:aliases: XL-34

The morning start is kept in the controller's flash beside the Bluetooth bond through switch-offs.
:::

:::{rul} The morning start is kept as 15 bytes with a CRC-8
:id: RUL-morning_start_15_bytes
:status: ruled
:verify: required
:tags: morning_start
:aliases: XL-34

The morning start is kept as 15 bytes with a CRC-8.
:::

:::{rul} A header saying "off" clears the morning start
:id: RUL-header_off_clears_morning
:status: ruled
:verify: required
:tags: morning_start
:aliases: XL-34

A header saying "off" clears the morning start.
:::

### The morning start's alarm

```{needtable}
:tags: morning_alarm
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} One alarm at a time, always the next start
:id: RUL-one_alarm_the_next_start
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

One alarm at a time, always the next start.
:::

:::{rul} The next start is worked out again at every push and setting of the clock, after every wake too
:id: RUL-next_start_worked_out_again
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

The next start is worked out again at every push and every setting of the clock, the one after a wake included
({need}`RUL-clock_set_again_after_start`) — so a time zone or a daylight-saving change the phone sends at a morning push moves
the next start with it.
:::

:::{rul} After the last day there is no alarm
:id: RUL-no_alarm_after_last_day
:status: ruled
:verify: required
:tags: morning_alarm
:aliases: XL-35

After the last day there is no alarm.
:::

:::{rul} The start stays at the same local time through the zone's clock change
:id: RUL-start_keeps_local_time
:status: ruled
:verify: required
:tags: morning_alarm
:aliases: XL-35

The zone's next clock change is known ahead ({need}`RUL-morning_start_content`), and each day's start is reckoned with
the offset in force at that start: it stays at the same local time through the change.
:::

:::{rul} A start time the clock change repeats comes once, the first time
:id: RUL-repeated_start_comes_once
:status: ruled
:verify: required
:tags: morning_alarm
:aliases: XL-35

A start time the clock change repeats comes once, the first time.
:::

:::{rul} A start time the clock change skips comes later by what was skipped
:id: RUL-skipped_start_comes_later
:status: ruled
:verify: required
:tags: morning_alarm
:aliases: XL-35

A start time the clock change skips comes later on the clock by what was skipped (as the phone's own clock resolves it).
:::

:::{rul} The alarm is moved before its flag is cleared
:id: RUL-alarm_moved_before_flag
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

The alarm is moved to the next start before its flag is cleared: cleared while the alarm's minute still matches, the flag
comes back. With no next start it is not moved but switched off ({need}`RUL-no_alarm_after_last_day`).
:::

:::{rul} At the alarm, switched off, the X1 switches on and logs
:id: RUL-alarm_switches_on
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

At the alarm (`/INT`, P0.31), switched off, the X1 switches on and logs — on its charger too
({need}`RUL-too_empty_stays_off`).
:::

:::{rul} The alarm wakes the X1 from the deepest sleep
:id: RUL-alarm_wakes_deepest_sleep
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

The alarm (`/INT`, P0.31) is also a wake from the deepest sleep.
:::

:::{rul} The alarm's wake from the deepest sleep is told by the pins' latch
:id: RUL-alarm_wake_told_by_latch
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

The alarm's wake from the deepest sleep is told by the pins' latch, since the RTC has lost the alarm with its power by
the time the program starts.
:::

:::{rul} At the alarm, already on, only the push window opens
:id: RUL-alarm_on_opens_window_only
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

At the alarm, already on, only the push window opens.
:::

:::{rul} The alarm's window is told to the phone as the morning start's
:id: RUL-alarm_window_told_as_morning
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

The push window of the alarm is told to the phone as the morning start's ({need}`RUL-msg_81_window_flags`), unless another
cause came after it before the push.
:::

:::{rul} A start that came while the clock was empty is made up for
:id: RUL-missed_start_made_up
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

A start that came while the clock was empty, since the controller started, is made up for as soon as the clock has a
time, by the receiver or a push ({need}`RUL-too_empty_stays_off`).
:::

:::{rul} A missed start is judged by the schedule held while the clock was empty
:id: RUL-missed_start_by_schedule_held
:status: ruled
:verify: device
:tags: morning_alarm

Whether a start was missed is judged by the schedule the X1 held while its clock was empty. When a push gives the clock its
time, that is the schedule held before that push's header: a morning start the header itself brings, or moves to an hour
already past that day, never came, and is not made up.
:::

:::{rul} An alarm that fires while a header is taken is acted on
:id: RUL-alarm_not_lost_at_header
:status: ruled
:verify: device
:tags: morning_alarm

An alarm that fires while a push's header is being taken (the copying of the orbit files kept can take seconds) is acted on
before the header's schedule moves the alarm: that morning's start is not lost.
:::

:::{rul} No deepest sleep with an alarm fired and not yet acted on
:id: RUL-alarm_fired_no_sleep
:status: ruled
:verify: device
:tags: morning_alarm

The X1 does not go to its deepest sleep in the turn in which the alarm has fired and has not yet been acted on: the start
is taken at the next turn.
:::

:::{rul} An arming the clock chip refused is tried again before the deepest sleep
:id: RUL-alarm_armed_again_before_sleep
:status: ruled
:verify: device
:tags: morning_alarm

With a morning start set, the clock good and no alarm armed, the arming is tried once more just before the deepest sleep:
one exchange with the clock chip that failed does not cost every morning after it.
:::

:::{rul} A missed start is made up for only if it came after the last switch-off
:id: RUL-missed_start_not_once_on
:status: ruled
:verify: device
:tags: morning_alarm
:aliases: XL-35

A start that came while the clock was empty is made up for only if it came after the last switch-off: one that came with the X1
on, or before it was switched on and off again, is not.
:::

## 9. The code

| | |
|---|---|
| `firmware/src/core/` | all of the above that needs no hardware: records, ring, sentences, drive, the battery log, light patterns |
| `firmware/src/main.cpp`, `variant/` | the board: pins, flash, receiver, radio, sleep, button |
| `firmware/test/` | `make -C firmware/test`: every rule of §5–§7 on a simulated flash, 3000 power cuts, a made-up drive checked by `fsck.fat` and read back file by file, and the barometer's constants read as Adafruit's library reads them. Needs `mtools` and `dosfstools` |
| `firmware/build` | makes `firmware/out/x1-logger-<version>.uf2`. It sends nothing to the device: flashing is copying that file ([`../docs/manual.md`](https://github.com/sigfridvonshrink/meshtracker-x1-logger/blob/main/docs/manual.md)) |
