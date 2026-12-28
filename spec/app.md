# What the app does

MeshTracker X1 Sync, the Android app beside the logger. Its code is in [`app/`](https://github.com/sigfridvonshrink/meshtracker-x1-logger/blob/main/app/); the X1's side is in [`firmware.md`](firmware.md).
A *push* is what the app calls a sync.

## 1. When

```{needtable}
:tags: window
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The app sends when the X1 calls
:id: RUL-app_sends_in_window
:status: ruled
:verify: device
:tags: window
:aliases: XP-1

The app sends when the X1 calls: while the X1 is visible over Bluetooth.
:::

:::{con} The X1's Bluetooth is off as soon as the data is in
:id: CON-bluetooth_off_when_data_in
:status: ruled
:tags: window
:aliases: XP-1
:follows_from: RUL-xfer_done_after_results, RUL-xfer_hangs_up_after_done, RUL-xfer_bluetooth_off_after_done

The X1 is visible no longer, its Bluetooth off, as soon as the data is in ({need}`RUL-push_both_hang_up`,
{need}`RUL-service_listens_15_s`).
:::

:::{rul} A connection that ends before any push came does not end the window
:id: RUL-early_end_keeps_window
:status: ruled
:verify: device
:tags: window
:aliases: XP-1

A connection that ends before any push came (a stranger's, a pairing given up, a push that failed early) does not end the
window: the X1 is visible again for what is left of it.
:::

:::{rul} A window takes three pushes at most
:id: RUL-three_pushes_a_window
:status: ruled
:verify: device
:tags: window
:aliases: XP-1

A window takes three pushes at most.
:::

### What wakes the app

```{needtable}
:tags: wake
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Once paired, Android starts the app when the X1 appears
:id: RUL-android_starts_app
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

Android's companion-device service wakes the app (`CompanionDeviceManager`, presence observing): once paired, Android
starts the app when the X1 appears.
:::

:::{rul} The app runs on Android 13 or higher
:id: RUL-app_android_13_or_higher
:status: ruled
:verify: device
:tags: wake

The app runs on Android 13 or higher: the oldest whose companion-device service knows a pairing by its number and tells
the app when the X1 appears.
:::

:::{rul} Android 13 to 15 are asked to watch by the X1's address
:id: RUL-watching_asked_by_address_before_16
:status: ruled
:verify: device
:tags: wake

Android 16 or higher is asked to watch for the X1 by the pairing, and tells its appearing as a presence event. Android 13
to 15 have not that form: they are asked by the X1's address, and tell its appearing in their own older call. What the app
does at an appearing, and when it asks again, is the same on all of them.
:::

:::{rul} The app needs no lasting notification to be woken
:id: RUL-no_lasting_notification
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

Woken by Android's companion-device service, the app has no lasting notification.
:::

:::{rul} Beside Android's service runs the fallback, a scan Android keeps for the app
:id: RUL-fallback_scan
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

Beside Android's companion-device service runs the fallback, a filtered scan Android keeps for the app
(`BluetoothLeScanner.startScan` with a `PendingIntent`).
:::

:::{rul} The fallback scan's filter is the X1's push service
:id: RUL-fallback_scan_filter
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

The fallback scan has the X1's push service as its filter ({need}`RUL-svc_advertising_uuid`).
:::

:::{rul} The fallback scan is low power
:id: RUL-fallback_scan_low_power
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

The fallback scan is low power.
:::

:::{rul} The fallback scan tells only the first match and the loss, or every advertisement where the chip does not filter
:id: RUL-fallback_scan_first_match
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

The fallback scan tells only the first match and the loss; where Android refuses that, the Bluetooth chip not filtering, it
tells every advertisement.
:::

:::{rul} The fallback scan is started at boot, at each opening and in each download job
:id: RUL-fallback_scan_started_again
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

The fallback scan is started at boot, whenever the app opens and in each download job, since a reboot or Bluetooth switched off
ends it; not again within a minute of a start that worked.
:::

:::{rul} The app goes by Bluetooth Low Energy, not by the Bluetooth switch
:id: RUL-app_goes_by_low_energy_not_switch
:status: ruled
:verify: required
:tags: wake

With the phone's Bluetooth switched off, Android may keep its low-energy side running for its own scanning; the X1 is then
seen and synced as with the switch on. So the app goes by whether Bluetooth Low Energy can be used, not by the switch: its
scans are tried, the pairing's state is read, and nothing is said to be off. Android may refuse the app's own scans in that
state and still watch for the X1 itself: nothing is said then either. With both off, the screen says that background
wake-up is off. Only the unpairing on Android 16 or higher asks for the switch itself
({need}`RUL-app_unpairing_removes_bond`).
:::

:::{rul} Whichever wake comes first starts the push
:id: RUL-first_wake_starts_push
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

Whichever comes first, Android's service or the scan, starts the push; the other finds one running or just done.
:::

:::{rul} While the app is open it scans for itself
:id: RUL-open_app_scans
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

While the app is open it scans for itself.
:::

:::{rul} The open app's scan is balanced
:id: RUL-open_app_scan_balanced
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

The open app's own scan is balanced — listening 1 s in 4.
:::

:::{rul} The open app's scan makes one start in 10 s at most
:id: RUL-open_app_one_start_in_10_s
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

The open app's own scan makes one start in 10 s at most, so a failed push is retried within the window.
:::

:::{rul} Each push records which woke it
:id: RUL-push_records_its_wake
:status: ruled
:verify: device
:tags: wake
:aliases: XP-11

Each push records which woke it ({need}`RUL-app_morning_push_shown_as`).
:::

:::{rul} The battery setting is not asked for
:id: RUL-battery_setting_not_asked
:status: ruled
:verify: none
:omit_reason: something not done, with Android's own behaviour as the reason; the manifest has no permission to ask for it
:tags: wake
:aliases: XP-11

The battery setting is not asked for: Android takes the app off its list of those not optimised at every "disappeared",
and puts it there itself while the X1 is present.
:::

### The push

```{needtable}
:tags: push_service
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The push runs in a short foreground service
:id: RUL-push_in_foreground_service
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

The push runs in a short foreground service: Android's presence comes and goes within the window, and each "disappeared"
unbinds the app.
:::

:::{rul} The push's service is started by the first wake
:id: RUL-push_at_first_wake
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

The push's service is started by whichever wake comes first: "appeared", a scan's find, or a pairing finished.
:::

:::{rul} One push at a time
:id: RUL-one_push_at_a_time
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

One push at a time.
:::

:::{rul} For 10 s after a push that worked no other is tried
:id: RUL-no_push_for_10_s
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

For 10 s after a push that worked no other wake starts one — the other wake of the same window; the service's own listening still
pushes to a new window ({need}`RUL-later_advertisement_new_window`).
:::

:::{rul} From 10 s to 90 s after a push that worked one is tried at a wake
:id: RUL-push_tried_to_90_s
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

From 10 s to 90 s after a push that worked one is tried at a wake, since a double-click again is meant.
:::

:::{rul} From 10 s to 90 s after a push that worked, an X1 not found within 6 s is no failure
:id: RUL-x1_not_found_6_s_no_failure
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

From 10 s to 90 s after a push that worked, an X1 not found within 6 s is no failure.
:::

:::{rul} After a push that worked the service listens for the X1 itself for 15 s
:id: RUL-service_listens_15_s
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

After a push that worked the service listens for the X1 itself for 15 s: a window may follow another at once — a cause that
came during a push, a switch-off or an unplugging just after it — and Android tells one "appeared" and one first match an
appearance.
:::

:::{rul} An advertisement 1.5 s or more after the hang-up is a new window, pushed to at once
:id: RUL-later_advertisement_new_window
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

While the service listens, an advertisement 1.5 s or more after the hang-up is a new window, pushed to at once.
:::

:::{rul} A push to such a new window is recorded as woken by the window after
:id: RUL-recorded_as_window_after
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

A push to a new window the service itself heard is recorded as woken by the window after.
:::

:::{rul} The service makes 3 pushes in a row at most
:id: RUL-three_pushes_in_a_row
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

The service makes 3 pushes in a row at most.
:::

:::{rul} A connection that does not come up is tried again, 3 attempts in all
:id: RUL-connection_three_attempts
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

A connection that does not come up is tried again, 3 attempts in all; from 10 s to 90 s after a push that worked a push started by a wake has one attempt alone ({need}`RUL-x1_not_found_6_s_no_failure`).
:::

:::{rul} The attempts at a connection are 2 s apart
:id: RUL-attempts_2_s_apart
:status: ruled
:verify: required
:tags: push_service
:aliases: XP-20

The attempts at a connection are 2 s apart.
:::

:::{rul} No attempt at a connection is begun later than 45 s after the first
:id: RUL-no_attempt_after_45_s
:status: ruled
:verify: required
:tags: push_service
:aliases: XP-20

No attempt at a connection is begun later than 45 s after the first.
:::

:::{rul} Of the attempts at a connection only the last failure is recorded and told
:id: RUL-only_last_failure_told
:status: ruled
:verify: required
:tags: push_service
:aliases: XP-20

Of the attempts at a connection only the last failure is recorded and told.
:::

:::{rul} The processor is kept awake for the push and the listening
:id: RUL-processor_kept_awake
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

The processor is kept awake for the push and the listening.
:::

:::{rul} The processor is kept awake 2 min at most a push
:id: RUL-awake_2_min_a_push
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

The processor is kept awake 2 min at most a push.
:::

:::{rul} Without "Nearby devices" no push is started
:id: RUL-no_push_without_nearby
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

Without "Nearby devices" no push is started.
:::

:::{rul} Without "Nearby devices" one failed sync is told, once an hour at most
:id: RUL-nearby_missing_told_hourly
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-20

Without "Nearby devices" one failed sync is recorded and told, once an hour at most.
:::

:::{rul} The X1 advertises every 100 ms for its whole 60 s
:id: RUL-x1_advertises_every_100_ms
:status: ruled
:verify: device
:tags: push_service
:aliases: XP-21

The X1 advertises every 100 ms for its whole 60 s.
:::

:::{con} The locked phone sees the X1 in about a second
:id: CON-locked_phone_sees_x1
:status: ruled
:tags: push_service
:follows_from: RUL-x1_advertises_every_100_ms

The phone, locked, then sees the X1 in ~1 s.
:::

### Android's watching

```{needtable}
:tags: watching
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Android's watching is stopped and started again 90 s after each push or "appeared"
:id: RUL-watching_again_after_90_s
:status: ruled
:verify: device
:tags: watching
:aliases: XP-22

Android's watching is stopped and started again 90 s after each push and its listening ({need}`RUL-service_listens_15_s`) or
"appeared", whichever is last: Android's own scan, which may have ended without a word, then starts again.
:::

:::{rul} Android's watching is stopped and started again in each download job
:id: RUL-watching_again_in_download_job
:status: ruled
:verify: device
:tags: watching
:aliases: XP-22

Android's watching is stopped and started again in each download job.
:::

:::{rul} Android's watching is started again when the app opens, if that has not worked for 6 h
:id: RUL-watching_again_at_app_open
:status: ruled
:verify: device
:tags: watching
:aliases: XP-22

Android's watching is stopped and started again when the app opens if that has not worked for 6 h.
:::

:::{rul} An inexact alarm starts Android's watching again after a push or "appeared", and at a retry
:id: RUL-watching_by_inexact_alarm
:status: ruled
:verify: device
:tags: watching
:aliases: XP-22

An inexact alarm stops Android's watching and starts it again 90 s after a push or "appeared"
({need}`RUL-watching_again_after_90_s`), and at each retry; a download job and the app's opening do it themselves, at once.
:::

:::{rul} Android's watching is never stopped and started again while a push runs
:id: RUL-watching_not_during_push
:status: ruled
:verify: required
:tags: watching
:aliases: XP-22

Android's watching is never stopped and started again while a push runs.
:::

:::{rul} Android's watching is never started again within 75 s of the X1 last seen
:id: RUL-watching_not_near_x1_seen
:status: ruled
:verify: required
:tags: watching
:aliases: XP-22

Android's watching is never stopped and started again within 75 s of the X1 last seen.
:::

:::{rul} Held up by a push or by the X1 just seen, the new start waits 90 s more
:id: RUL-watching_waits_90_s_more
:status: ruled
:verify: device
:tags: watching
:aliases: XP-22

While a push runs or within 75 s of the X1 last seen, the stopping and starting again of Android's watching waits 90 s more.
:::

:::{rul} A start of Android's watching refused is tried again
:id: RUL-watching_refused_tried_again
:status: ruled
:verify: device
:tags: watching
:aliases: XP-22

A start of Android's watching refused is tried again.
:::

:::{rul} A start of Android's watching refused twice in a row is told on the X1's card
:id: RUL-watching_refused_twice_told
:status: ruled
:verify: required
:tags: watching
:aliases: XP-22

A start of Android's watching refused twice in a row, the X1's card says so.
:::

## 2. What

```{needtable}
:tags: what_is_sent
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The app fetches the EPO files itself, from MediaTek's server
:id: RUL-app_fetches_epo_files
:status: ruled
:verify: required
:tags: watching
:aliases: XP-3

It fetches the EPO files itself, from MediaTek's server.
:::

:::{rul} The app offers the X1 the files it holds
:id: RUL-app_offers_what_it_holds
:status: ruled
:verify: device
:tags: what_is_sent
:aliases: XP-4

The app makes sure the X1 holds the full, most recent set of files: it offers what it holds that has not run out.
:::

:::{rul} The app sends the files the X1 lacks or holds older
:id: RUL-missing_or_older_sent
:status: ruled
:verify: required
:tags: what_is_sent
:aliases: XP-4

Of the files it offers, the app sends those the X1 lacks or holds older, or holds with the same first hour but another
CRC-32 ({need}`RUL-xfer_newer_by_first_hour`).
:::

:::{rul} The app sends the time at every push
:id: RUL-time_at_every_push
:status: ruled
:verify: required
:tags: what_is_sent
:aliases: XP-4

The app sends the time at every push.
:::

:::{rul} The app sends the phone's position when one is known
:id: RUL-position_when_known
:status: ruled
:verify: required
:tags: what_is_sent
:aliases: XP-4

The app sends the phone's position at every push that has one, no older than 12 hours ({need}`RUL-no_recent_position_time_alone`); the header says
whether one follows.
:::

:::{rul} The position is rounded on the phone to 0.1° before it leaves it
:id: RUL-position_rounded_before_leaving
:status: ruled
:verify: required
:tags: what_is_sent
:aliases: XP-5

The position is rounded on the phone to 0.1° before it leaves it, for the X1 (the receiver needs it within 30 km)
and for the forecast ({need}`RUL-cold_place_of_push`).
:::

:::{rul} The X1 keeps the position in its RAM only
:id: RUL-position_in_ram_only
:status: ruled
:verify: device
:tags: what_is_sent
:aliases: XP-5

The X1 keeps the position in its RAM only, never written.
:::

:::{con} The X1 never logs the position it was sent
:id: CON-position_never_logged
:status: ruled
:tags: what_is_sent
:aliases: XP-5
:follows_from: RUL-position_in_ram_only

The position the app sent is never logged by the X1.
:::

:::{con} The X1 uses only whole files whose checksum is right
:id: CON-x1_uses_whole_files
:status: ruled
:tags: what_is_sent
:aliases: XP-6
:follows_from: RUL-slot_used_when_whole, RUL-orbit_files_read_back

The X1 uses only whole files whose checksum is right.
:::

:::{con} With a file not whole or its checksum wrong, the X1 keeps the ones it had
:id: CON-x1_keeps_files_it_had
:status: ruled
:tags: what_is_sent
:aliases: XP-6
:follows_from: RUL-push_writes_unused_slot, RUL-slot_used_when_whole

When the files are not whole or their checksum is not right, the X1 keeps the ones it had.
:::

### Looking for newer files

```{needtable}
:tags: newer_files
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The files: GPS + GLONASS, Galileo and BDS
:id: RUL-three_epo_files
:status: ruled
:verify: required
:tags: newer_files
:aliases: XP-12

The files: GPS + GLONASS, Galileo and BDS (~130 KB).
:::

:::{rul} Every window looks for newer files first
:id: RUL-every_window_looks_first
:status: ruled
:verify: device
:tags: newer_files
:aliases: XP-12

**Every window looks for newer files first**.
:::

:::{rul} To look, the app fetches MediaTek's three .MD5 files
:id: RUL-md5_files_fetched
:status: ruled
:verify: required
:tags: newer_files
:aliases: XP-12

To look for newer files, the app fetches MediaTek's three `.MD5` files (37 bytes each).
:::

:::{rul} The app downloads only a file whose sum differs from the one it holds
:id: RUL-only_changed_downloaded
:status: ruled
:verify: required
:tags: newer_files
:aliases: XP-12

The app downloads only a file whose sum differs from the one it holds.
:::

:::{con} After looking, the app sends the newest set
:id: CON-newest_set_sent
:status: ruled
:tags: newer_files
:aliases: XP-12
:follows_from: RUL-every_window_looks_first, RUL-header_after_check, RUL-app_offers_what_it_holds

After looking for newer files and downloading them, the app sends the newest set.
:::

:::{rul} The looking and the downloads take 10 s at most, then the set held is sent
:id: RUL-looking_10_s_at_most
:status: ruled
:verify: device
:tags: newer_files
:aliases: XP-12

**10 s at most** for all of the looking and downloading; after them the app sends the set it holds.
:::

:::{rul} With no network or a failure, the app sends the set it holds
:id: RUL-set_held_sent_on_failure
:status: ruled
:verify: device
:tags: newer_files
:aliases: XP-12

With no network or a failure, the app sends the set it holds ({need}`RUL-app_offers_what_it_holds`,
{need}`RUL-time_and_position_alone`).
:::

:::{rul} A download still going after the 10 s finishes for the next window
:id: RUL-late_download_finishes
:status: ruled
:verify: device
:tags: newer_files
:aliases: XP-12

A download still going after the 10 s finishes for the next window.
:::

:::{rul} No limit on how often a push or the menu looks for newer files
:id: RUL-no_limit_on_looking
:status: ruled
:verify: required
:tags: newer_files
:aliases: XP-12

There is no limit on how often the app looks for newer files at a push or from the ⋮ menu; when it opens it looks only if
the last whole check is 6 h old or more.
:::

:::{rul} The app connects to the X1 while it looks for newer files
:id: RUL-app_connects_during_check
:status: ruled
:verify: device
:tags: newer_files
:aliases: XP-12

The app connects to the X1 while it looks for newer files, so that the X1's window loses as little as possible.
:::

:::{rul} The app sends the header when the check is over
:id: RUL-header_after_check
:status: ruled
:verify: device
:tags: newer_files
:aliases: XP-12

The app sends the header when the check for newer files is over.
:::

:::{rul} Between windows the same check runs every 6 h when there is a network
:id: RUL-check_every_6_h
:status: ruled
:verify: device
:tags: newer_files
:aliases: XP-12

Between windows the same check for newer files runs every 6 h when there is a network, for a window without one.
:::

:::{rul} Mobile data is allowed for the files
:id: RUL-mobile_data_allowed
:status: ruled
:verify: device
:tags: newer_files
:aliases: XP-12

Mobile data is allowed for the check and the downloads.
:::

:::{rul} The requests carry a fixed User-Agent, nothing of the phone
:id: RUL-epo_user_agent
:status: ruled
:verify: required
:tags: newer_files
:aliases: XP-12

The requests for the files carry a fixed `User-Agent`, `X1Sync`: nothing of the phone.
:::

### The check of a fetched file

```{needtable}
:tags: file_check
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Each file is fetched over https, never plain http
:id: RUL-epo_over_https
:status: ruled
:verify: required
:tags: file_check
:aliases: XP-13

Each file is fetched over `https` (the server serves both; plain `http` is never used).
:::

:::{rul} Each file fetched is checked against MediaTek's .MD5
:id: RUL-epo_md5_checked
:status: ruled
:verify: required
:tags: file_check
:aliases: XP-13

Each file fetched is checked against MediaTek's `.MD5`.
:::

:::{rul} Each file fetched is checked to be no larger than the X1's slot for it
:id: RUL-epo_fits_slot
:status: ruled
:verify: required
:tags: file_check
:aliases: XP-13

Each file fetched is checked for sense: no larger than the X1's slot for it.
:::

:::{rul} Each file fetched is checked to be of whole records
:id: RUL-epo_whole_records
:status: ruled
:verify: required
:tags: file_check
:aliases: XP-13

Each file fetched is checked for sense: whole records.
:::

:::{rul} Each file fetched is checked to have its sets in order, 6 hours apart, none missing
:id: RUL-epo_sets_in_order
:status: ruled
:verify: required
:tags: file_check
:aliases: XP-13

Each file fetched is checked for sense: its sets in order and 6 hours apart with none missing.
:::

:::{rul} Each file fetched is checked to have 4 sets for each of its days
:id: RUL-epo_sets_as_days
:status: ruled
:verify: required
:tags: file_check
:aliases: XP-13

Each file fetched is checked for sense: 4 sets for each of its days.
:::

:::{rul} Each file fetched is checked not to have run out
:id: RUL-epo_not_run_out
:status: ruled
:verify: required
:tags: file_check
:aliases: XP-13

Each file fetched is checked for sense: not yet run out.
:::

:::{rul} An answer longer than the slot is dropped, never read whole
:id: RUL-epo_too_long_dropped
:status: ruled
:verify: required
:tags: file_check
:aliases: XP-13

An answer longer than the X1's slot for the file is dropped as soon as it passes that size, never read whole.
:::

:::{rul} A file that does not match its .MD5 is dropped and the one held stays
:id: RUL-epo_md5_mismatch_dropped
:status: ruled
:verify: required
:tags: file_check
:aliases: XP-13

A file that does not match its `.MD5` is dropped and the one held stays: the server's caches can give the two from
different hours.
:::

:::{rul} A file from the server never takes the place of a newer one held
:id: RUL-epo_never_older
:status: ruled
:verify: required
:tags: file_check

A file fetched from the server takes the place of the one held only when its first hour is not earlier: a cache that still
serves an earlier file and its MD5 together does not put the newer one back.
:::

:::{con} After a file dropped, the next window tries again
:id: CON-next_window_tries_again
:status: ruled
:tags: file_check
:aliases: XP-13
:follows_from: RUL-every_window_looks_first, RUL-only_changed_downloaded, RUL-epo_md5_mismatch_dropped

After a file that did not match its `.MD5` or failed another of these checks, the next window tries again.
:::

### Where the position comes from

```{needtable}
:tags: position
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The position comes from Android's coarse location only
:id: RUL-position_from_coarse_location
:status: ruled
:verify: device
:tags: position
:aliases: XP-14

The position comes from Android's coarse location only (~2 km).
:::

:::{rul} The app never asks for the precise location
:id: RUL-precise_location_never_asked
:status: ruled
:verify: device
:tags: position
:aliases: XP-14

The app never asks for the precise location.
:::

:::{rul} Without location allowed all the time, a push with the app closed has no position
:id: RUL-location_not_always_time_alone
:status: ruled
:verify: device
:tags: position
:aliases: XP-14

Without location allowed all the time, a push with the app closed sends the time without a position: Android gives the
position to a closed app only with that.
:::

:::{rul} With no position known from the last 12 hours, the time goes without one
:id: RUL-no_recent_position_time_alone
:status: ruled
:verify: device
:tags: position
:aliases: XP-14

With no position known from the last 12 hours, the time goes without a position.
:::

:::{rul} With no fresh files, the time and position are sent without them
:id: RUL-time_and_position_alone
:status: ruled
:verify: required
:tags: position
:aliases: XP-15

With no fresh files, the time, and the position when one is known, are sent without them: they let the receiver use what
it holds, and EPOC.
:::

## 3. The link

:::{rul} Paired with a PIN, so that only the paired phone can write
:id: RUL-only_paired_phone_writes
:status: ruled
:verify: device
:tags: position
:aliases: XP-7

The phone and the X1 are paired with a PIN, so that only the paired phone can write.
:::

### The PIN

```{needtable}
:tags: pin
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The PIN is shown nowhere else than on the drive
:id: RUL-pin_nowhere_else
:status: ruled
:verify: none
:omit_reason: says what is not done: no test can show that the PIN appears in no other place
:tags: pin
:aliases: XP-8

The X1's PIN is shown nowhere else than on its USB drive.
:::

:::{rul} The PIN comes from the controller's random number generator
:id: RUL-pin_random
:status: ruled
:verify: device
:tags: pin
:aliases: XP-8

The PIN is six digits from the controller's random number generator (the time is known to anyone).
:::

:::{con} The phone bonded needs no PIN again
:id: CON-paired_phone_needs_no_pin
:status: ruled
:tags: pin
:aliases: XP-8
:follows_from: RUL-pair_one_bond, RUL-pair_pin_as_passkey

A phone already paired needs no PIN again, while it is the one bonded ({need}`RUL-pair_one_bond`).
:::

:::{con} Pairing takes the cable
:id: CON-pairing_takes_the_cable
:status: ruled
:tags: pin
:follows_from: RUL-pin_file, RUL-pin_nowhere_else

Pairing takes the cable.
:::

### What the X1 gives

```{needtable}
:tags: x1_gives
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Nothing can be read through the X1's service
:id: RUL-service_not_readable
:status: ruled
:verify: device
:tags: x1_gives
:aliases: XP-9

Nothing can be read through the X1's service: in a push the X1 **sends**.
:::

:::{con} The X1 sends to the paired phone only
:id: CON-x1_sends_to_paired_only
:status: ruled
:tags: x1_gives
:aliases: XP-9
:follows_from: RUL-svc_result_notified_by_x1, RUL-svc_encrypted_only, RUL-pair_one_bond

What the X1 sends in a push, it sends to the paired phone only.
:::

:::{rul} In a push the X1 sends its state
:id: RUL-x1_sends_state
:status: ruled
:verify: required
:tags: x1_gives
:aliases: XP-9

In a push the X1 sends its state: its battery and charge, the firmware's version, and the CRC-16 of the table and of the curve in
use.
:::

:::{rul} In a push the X1 sends its battery log
:id: RUL-x1_sends_battery_log
:status: ruled
:verify: required
:tags: x1_gives
:aliases: XP-9

In a push the X1 sends its battery log: voltage, temperature, state and time.
:::

:::{rul} The X1 never sends a track
:id: RUL-x1_never_sends_track
:status: ruled
:verify: none
:omit_reason: says what is not done: no message of the protocol carries a track, and no test can show that none is ever sent
:tags: x1_gives
:aliases: XP-9

The X1 never sends a track: the tracks come off over the USB drive alone.
:::

:::{rul} The X1 never sends a position
:id: RUL-x1_never_sends_position
:status: ruled
:verify: none
:omit_reason: says what is not done: no message of the protocol from the X1 carries a position, and no test can show that none is ever sent
:tags: x1_gives
:aliases: XP-9

The X1 never sends a position.
:::

### The course of a push

```{needtable}
:tags: push_course
:columns: id;title
:style: table
:sort: lineno
```

:::{con} A push goes over the bond's encryption
:id: CON-push_encrypted
:status: ruled
:tags: push_course
:aliases: XP-16
:follows_from: RUL-svc_two_characteristics, RUL-svc_encrypted_only

A push goes over the bond's encryption.
:::

:::{rul} A push begins with a header
:id: RUL-push_header_first
:status: ruled
:verify: required
:tags: push_course
:aliases: XP-16

In a push the phone sends a header first.
:::

:::{rul} The header carries the UTC time
:id: RUL-header_has_time
:status: ruled
:verify: required
:tags: push_course
:aliases: XP-16

The header carries the UTC time.
:::

:::{rul} The header carries the position at 0.1°
:id: RUL-header_has_position
:status: ruled
:verify: required
:tags: push_course
:aliases: XP-16

The header carries the position at 0.1° ({need}`RUL-position_when_known`).
:::

:::{rul} The header names each file the phone holds that has not run out, with its size and checksum
:id: RUL-header_has_files_held
:status: ruled
:verify: device
:tags: push_course
:aliases: XP-16

The header carries each file the phone holds that has not run out, with its size and checksum.
:::

:::{rul} While logging, the X1 passes the header's time to the receiver at once
:id: RUL-header_time_to_receiver
:status: ruled
:verify: required
:tags: push_course
:aliases: XP-16

While logging, the X1 passes the header's time to the receiver at once, or as soon as the receiver is set up.
:::

:::{rul} While logging, the X1 passes the header's position to the receiver after the time
:id: RUL-header_position_to_receiver
:status: ruled
:verify: required
:tags: push_course
:aliases: XP-16

While logging, the X1 passes the header's position, when it has one, to the receiver right after the time
({need}`RUL-xfer_receiver_given_position`).
:::

:::{rul} The X1 answers the header with the files it wants
:id: RUL-x1_answers_files_wanted
:status: ruled
:verify: required
:tags: push_course
:aliases: XP-9, XP-16

After the header the X1 answers which files it wants.
:::

:::{rul} The phone sends the files the X1 wants
:id: RUL-phone_sends_files_wanted
:status: ruled
:verify: required
:tags: push_course
:aliases: XP-16

The phone then sends the files the X1 wants.
:::

:::{rul} The X1 sends each file's result
:id: RUL-x1_sends_file_results
:status: ruled
:verify: device
:tags: push_course
:aliases: XP-9, XP-16

The X1 sends its result per file.
:::

:::{rul} After done both hang up
:id: RUL-push_both_hang_up
:status: ruled
:verify: device
:tags: push_course
:aliases: XP-16

At the end of a push — the results, the table and the curve, the phone's end, the battery log, done — both hang up.
:::

:::{con} How long a push takes
:id: CON-push_duration
:status: ruled
:tags: push_course
:follows_from: RUL-push_header_first, RUL-x1_answers_files_wanted, RUL-phone_sends_files_wanted, RUL-x1_sends_file_results

A push takes about a second when the X1 is up to date, 5–15 s for the whole set.
:::

## 4. The app itself

```{needtable}
:tags: app_identity
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The app is in Kotlin
:id: RUL-app_in_kotlin
:status: ruled
:verify: none
:omit_reason: the language of the source, not a behaviour
:tags: app_identity
:aliases: XP-10

The app is in Kotlin.
:::

:::{rul} The app is installed from its APK
:id: RUL-app_installed_by_apk
:status: ruled
:verify: none
:omit_reason: something a person does
:tags: app_identity
:aliases: XP-10

The app is installed from its APK, by `adb` from a computer or by copying it to the phone.
:::

:::{rul} The app is named MeshTracker X1 Sync
:id: RUL-app_full_name
:status: ruled
:verify: device
:tags: app_identity
:aliases: XP-10

The app is named **MeshTracker X1 Sync**.
:::

:::{rul} The app's package
:id: RUL-app_package
:status: ruled
:verify: device
:tags: app_identity
:aliases: XP-10

The app's package is `io.github.sigfridvonshrink.meshtrackerx1sync`.
:::

:::{rul} Under its launcher icon the app is X1 Sync
:id: RUL-app_launcher_name
:status: ruled
:verify: device
:tags: app_identity
:aliases: XP-10

Under its launcher icon the app is **X1 Sync**, as the full name is cut there.
:::

### The one screen

```{needtable}
:tags: app_screen
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The app has one screen, but for How to
:id: RUL-app_one_screen
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

The app has one screen; *How to* ({need}`RUL-app_howto_in_app`) takes its place until Back.
:::

:::{rul} The screen is Material 3
:id: RUL-app_material_3
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

The screen is Material 3.
:::

:::{rul} The screen follows the phone's light or dark setting
:id: RUL-app_light_or_dark
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

The screen follows the phone's light or dark setting.
:::

:::{rul} The screen is in the phone's Material You colours
:id: RUL-app_material_you_colours
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

The screen is in the phone's Material You colours (but {need}`RUL-app_dial_palette`, {need}`RUL-app_failure_orange`, the failure's mark on
the last sync's card, orange too, and the how-to's pictures of the light, in the light's own colours on black).
:::

:::{rul} The screen has no push controls
:id: RUL-app_no_push_controls
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

The screen has no push controls: the X1 starts every push.
:::

:::{rul} The app only says to double-click the X1
:id: RUL-app_says_double_click
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

As the X1 starts every push, the app only says "Double-click the X1 near the phone to sync", where the X1's orbits have
run out or are not known.
:::

:::{rul} What the code calls a push is a sync to the user
:id: RUL-app_one_word_sync
:status: ruled
:verify: required
:tags: app_screen
:aliases: XP-17

On the screen and in the notifications what the code calls a push is a **sync** throughout (one word for what was
shown as push, update and sync); the how-to's `push` is the characteristic's own name ({need}`RUL-svc_two_characteristics`).
:::

:::{rul} The actionable come first
:id: RUL-app_actionable_first
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

The actionable come first: the X1's card; the battery's warning ({need}`RUL-app_warning_under_12_h`), when there is one;
the charge nag's checkbox ({need}`RUL-app_nag_checkbox`); the morning start's card ({need}`RUL-app_morning_checkbox`);
then the orbit files (the smaller card, so less to scroll past), the battery card, the last sync, the last 7 days' syncs, the last 7 days' charging, and the sync log. The
Set-up card, when there is one, follows the X1's ({need}`RUL-app_setup_card`).
:::

:::{rul} The sync log comes last on the screen
:id: RUL-app_synclog_last
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

The sync log comes last on the screen, as it grows.
:::

:::{rul} Until an X1 is paired only the pairing, the Set-up and the orbit files are shown
:id: RUL-app_cards_before_pairing
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

Until an X1 is paired only the pairing card, the Set-up card while anything is missing ({need}`RUL-app_setup_card`) and the
orbit files are shown, and the battery card in the case of {need}`RUL-app_unpaired_battery_card`.
:::

:::{rul} With no X1 paired, the battery card shows when loaded logs gave a table and no battery was told yet
:id: RUL-app_unpaired_battery_card
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

Until an X1 is paired the battery card is shown too when loaded logs gave a table and no battery has been told yet
({need}`RUL-app_card_from_log_alone`).
:::

:::{rul} The ⋮ menu
:id: RUL-app_menu
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

The ⋮ menu: *Download orbits now*, *Export all battery logs*, *Load battery logs*
({need}`RUL-load_from_menu`) and *How to* ({need}`RUL-app_howto_in_app`).
:::

:::{rul} The ⋮ menu has Unpair the X1 while an X1 is paired or its pairing is not finished
:id: RUL-app_menu_unpair
:status: ruled
:verify: device
:tags: app_screen
:aliases: XP-17

While an X1 is paired, or its pairing is not finished ({need}`RUL-app_pairing_not_finished`), the ⋮ menu has *Unpair the X1*
({need}`RUL-app_unpairing_asks_first`).
:::

### The X1's card and its dial

```{needtable}
:tags: app_dial
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The screen shows whether the X1 is paired
:id: RUL-app_x1_pairing_state
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

The screen shows the X1: not paired, pairing not finished, or paired; with Bluetooth off or without Nearby devices, when
this cannot be told, the X1's card is shown without the word "Paired".
:::

:::{rul} The screen shows when the X1 was last seen
:id: RUL-app_x1_last_seen
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

The screen shows when the X1 was last seen.
:::

:::{rul} What the X1 holds is what it took or did not want at its last whole push
:id: RUL-app_x1_holds_from_last_push
:status: ruled
:verify: required
:tags: app_dial
:aliases: XP-17

What the X1 holds is what it took or did not want at the last push in which every file was whole and right; a push that failed
leaves the set before, unless it failed for the battery log alone ({need}`RUL-app_log_fails_alone`), and an unpairing empties
it ({need}`RUL-service_not_readable`).
:::

:::{rul} A dial of time shows how long the X1's orbits keep it starting fast
:id: RUL-app_dial_of_time
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

How long the X1's orbits keep it starting fast is shown as **a dial of time**.
:::

:::{rul} The dial is of the set the X1 holds as its last push left it
:id: RUL-app_dial_set_held
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

The dial is of the set the X1 holds as its last push left it.
:::

:::{con} The dial changes only at a push
:id: CON-app_dial_changes_at_push
:status: ruled
:tags: app_dial
:aliases: XP-17
:follows_from: RUL-app_dial_set_held, RUL-app_x1_holds_from_last_push

The dial's set is changed only at a push, never at a download ({need}`RUL-app_x1_holds_from_last_push`).
:::

:::{rul} The dial has one arc per file the X1 holds
:id: RUL-app_dial_arc_per_file
:status: ruled
:verify: required
:tags: app_dial
:aliases: XP-17

The dial has one arc per file the X1 holds, concentric.
:::

:::{rul} The dial's longest coverage is outside
:id: RUL-app_dial_longest_outside
:status: ruled
:verify: required
:tags: app_dial
:aliases: XP-17

On the dial the longest coverage is outside and the others inside it by decreasing span.
:::

:::{rul} Paired and with no file known on the X1, the card says "Not synced yet"
:id: RUL-app_dial_no_files
:status: ruled
:verify: required
:tags: app_dial

Paired and with no orbit file known on the X1 (a first pairing, before its first sync), the X1's card shows the dial with no
ring and "—", "Not synced yet" and "Double-click the X1 near the phone to sync".
:::

:::{rul} Synced, and still no file on the X1: the card says so
:id: RUL-app_dial_synced_no_files
:status: ruled
:verify: required
:tags: app_dial

After a push that worked, with no orbit file known on the X1 (the phone had none to give: no internet yet, or MediaTek's
server not answering), the X1's card says "No orbits on the X1" and that the phone fetches them when it has the internet and
gives them at the next sync, not "Not synced yet".
:::

:::{rul} Every date shown is the day in the phone's zone
:id: RUL-app_dates_local
:status: ruled
:verify: required
:tags: app_dial

Every date the app shows is the day in the phone's time zone, as its "today" and "yesterday" are: the day the battery was
last measured, the last full run, and the dates of a file of logs to load. The days inside the working-out stay UTC, so that
the same logs give the same results on any phone.
:::

:::{rul} The dial's full circle is the longest span
:id: RUL-app_dial_full_circle
:status: ruled
:verify: required
:tags: app_dial
:aliases: XP-17

The dial's full circle is the longest span among the files (first record to stop).
:::

:::{rul} The dial's top is the latest stop
:id: RUL-app_dial_top_latest_stop
:status: ruled
:verify: required
:tags: app_dial
:aliases: XP-17

The dial's top is the latest stop.
:::

:::{rul} Each arc is its file's whole coverage on the dial's scale
:id: RUL-app_dial_arc_whole_coverage
:status: ruled
:verify: required
:tags: app_dial
:aliases: XP-17

Each arc of the dial is its file's whole coverage placed on that scale.
:::

:::{rul} An arc's part before now is faint, the rest solid
:id: RUL-app_dial_past_faint
:status: ruled
:verify: required
:tags: app_dial
:aliases: XP-17

An arc's part before now is faint, the rest solid, so each arc shrinks counterclockwise toward its stop as time passes.
:::

:::{rul} The dial's colours are from a colour-blind-safe palette
:id: RUL-app_dial_palette
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

The dial's colours are from a colour-blind-safe palette (Okabe–Ito).
:::

:::{rul} The dial's legend is a card with a line for each arc
:id: RUL-app_dial_legend
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

The dial's legend is a card with a line for each arc, its colour and system; with nothing held there is none.
:::

:::{rul} Tapped, the legend opens to each arc by its place
:id: RUL-app_dial_legend_opens
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

The dial's legend opens when tapped to each arc by its place and its system with its stop and time left, so no colour is
needed to read it.
:::

:::{rul} The legend takes the place of the card of each system's orbits
:id: RUL-app_dial_legend_replaces_card
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

The dial's legend takes the place of the card of each system's orbits on the phone and on the X1.
:::

:::{rul} The dial has no caption
:id: RUL-app_dial_no_caption
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

The dial has no caption (it explains itself).
:::

:::{rul} In the dial's middle, how long the fast starts last
:id: RUL-app_dial_middle
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

In the dial's middle: how long the fast starts last, until the first file runs out.
:::

:::{rul} Beside the dial, when the fast starts run out
:id: RUL-app_dial_beside_run_out
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

Beside the dial, while they last: when the fast starts run out; else to double-click the X1
({need}`RUL-app_says_double_click`).
:::

:::{rul} Beside the dial, when the last push that worked was
:id: RUL-app_dial_beside_last_push
:status: ruled
:verify: device
:tags: app_dial
:aliases: XP-17

Beside the dial, once a push has worked: when the last that worked was.
:::

:::{rul} No signal of newer orbits on the phone
:id: RUL-app_no_newer_orbits_signal
:status: ruled
:verify: none
:omit_reason: a thing the app does not have, with the reason for it; no code carries it out
:tags: app_dial
:aliases: XP-17

**No signal of newer orbits on the phone**, but for the answer to *Download orbits now* ({need}`RUL-app_menu`): every window
is a whole push (`firmware.md` {need}`RUL-bluetooth_only_for_push`) — at the switch-on and off, at the cable — so it would ask
the user for nothing those do not already do.
:::

### The orbit files, the last push and the sync log

```{needtable}
:tags: app_history
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} When the files were last checked against MediaTek's server
:id: RUL-app_files_last_checked
:status: ruled
:verify: device
:tags: app_history
:aliases: XP-17

The screen shows when the files were last checked against MediaTek's server.
:::

:::{rul} When the newest of the files was downloaded
:id: RUL-app_files_downloaded
:status: ruled
:verify: device
:tags: app_history
:aliases: XP-17

The screen shows when the newest of the files was downloaded.
:::

:::{rul} When the last look failed, why and when
:id: RUL-app_files_look_failed
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

When the last look at MediaTek's server failed, the screen shows why and when.
:::

:::{rul} The last push on the screen
:id: RUL-app_last_push
:status: ruled
:verify: device
:tags: app_history
:aliases: XP-17

The screen shows the last push: when, result, files, size, duration.
:::

:::{rul} The last push shows whether the time and place were sent
:id: RUL-app_last_push_time_place
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

The last push shows whether the time and place were sent — also of a sync that failed once its header was written.
:::

:::{rul} The last push shows the files sent
:id: RUL-app_last_push_files_sent
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

The last push shows the files sent — what the receiver took is known to the X1 alone.
:::

:::{rul} The last 7 days on the screen
:id: RUL-app_last_7_days
:status: ruled
:verify: device
:tags: app_history
:aliases: XP-17

The screen shows the last 7 days: syncs, failed, sent, median duration of those that worked.
:::

:::{rul} The sync log shows its last 3 lines
:id: RUL-app_synclog_last_3_lines
:status: ruled
:verify: device
:tags: app_history
:aliases: XP-17

The sync log shows the last 3 lines, a line each.
:::

:::{rul} The sync log opens by a tap on its title
:id: RUL-app_synclog_opens
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

The sync log opens — by a tap on its title — to every line of the last 7 days under day headings.
:::

:::{rul} The sync log keeps nothing older than 7 days
:id: RUL-app_synclog_7_days_kept
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17, XP-32

The sync log keeps nothing older than the last 7 days.
:::

:::{rul} A sync log line marks its result by a sign as well as a colour
:id: RUL-app_synclog_signs
:status: ruled
:verify: device
:tags: app_history
:aliases: XP-17

A line of the sync log marks its result by a sign as well as a colour — ✓ files taken, ! failed, an empty ring up to date.
:::

:::{rul} A failure is orange, never red against green
:id: RUL-app_failure_orange
:status: ruled
:verify: device
:tags: app_history
:aliases: XP-17

In the sync log a failure is orange, never red against green.
:::

:::{rul} Each sync log line shows the percent
:id: RUL-app_synclog_percent
:status: ruled
:verify: device
:tags: app_history
:aliases: XP-32

Each sync log line shows the X1's percent, when the sync got as far as the X1 telling it.
:::

:::{rul} A charge is a line of the sync log of its own
:id: RUL-app_synclog_charge_line
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

A charge is a line of the sync log of its own, at its unplugging: "⚡ 21:34 · unplugged at 81 %".
:::

:::{rul} What stands under a charge's line
:id: RUL-app_synclog_charge_opens
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

Under a charge's line in the sync log stands "52 → 81 % in 1 h 29 · 3.1 min/% · 5 min past 80 % · +0.29 cycles"; the rate, the
time past 80 % and the cycles only when there are any.
:::

:::{rul} The last 7 days' charging is a card of its own
:id: RUL-app_week_charging_card
:status: ruled
:verify: device
:tags: app_history
:aliases: XP-17

**The last 7 days' charging** is a card of its own before the sync log, the fixed before the long.
:::

:::{rul} The last 7 days' charging: charges and cycles
:id: RUL-app_week_charging_cycles
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

The last 7 days' charging shows the charges and the cycles they added.
:::

:::{rul} The last 7 days' charging: the median rate
:id: RUL-app_week_charging_rate
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

The last 7 days' charging shows the median rate of the charges that gained 5 % or more.
:::

:::{rul} The last 7 days' charging: the range of the unplugging's charge
:id: RUL-app_week_charging_range
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

The last 7 days' charging shows the range of the unplugging's charge.
:::

:::{rul} The last 7 days' charging: charges past 80 %
:id: RUL-app_week_charging_past_80
:status: ruled
:verify: required
:tags: app_history
:aliases: XP-17

The last 7 days' charging shows the charges past 80 %.
:::

### The Set-up card

```{needtable}
:tags: app_setup
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A Set-up card while Android withholds anything the app needs
:id: RUL-app_setup_card
:status: ruled
:verify: device
:tags: app_setup
:aliases: XP-17

While Android withholds anything the app needs, a **Set-up card** follows the X1's or the pairing card.
:::

:::{rul} What the Set-up card lists
:id: RUL-app_setup_needs
:status: ruled
:verify: required
:tags: app_setup
:aliases: XP-17

The Set-up card lists Nearby devices, Notifications, Approximate location, Location all the time.
:::

:::{rul} The Set-up card gives each need's state in words
:id: RUL-app_setup_state_in_words
:status: ruled
:verify: required
:tags: app_setup
:aliases: XP-17

On the Set-up card each need has its state in words.
:::

:::{rul} The Set-up card gives each need not yet allowed a button, Open settings beside it
:id: RUL-app_setup_buttons
:status: ruled
:verify: device
:tags: app_setup
:aliases: XP-17

On the Set-up card each need not yet allowed has a button, *Open settings* beside it; Location all the time has them only
once the approximate location is allowed.
:::

:::{rul} The Set-up card goes when nothing is missing
:id: RUL-app_setup_goes
:status: ruled
:verify: device
:tags: app_setup
:aliases: XP-17

The Set-up card goes when nothing is missing.
:::

:::{rul} Nothing is asked for at launch
:id: RUL-app_nothing_asked_at_launch
:status: ruled
:verify: device
:tags: app_setup
:aliases: XP-17

Nothing is asked for at launch.
:::

### Pairing and unpairing in the app

```{needtable}
:tags: app_pairing
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Pairing once: Android's own device chooser, then the PIN
:id: RUL-app_pairing_chooser_pin
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

Pairing once: Android's own device chooser, then the PIN.
:::

:::{rul} Paired, the app pushes at once
:id: RUL-app_paired_pushes_at_once
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

Paired, the app pushes at once, in the window the pairing was done in.
:::

:::{con} The pairing's window ends with its push
:id: CON-app_pairing_window_ends
:status: ruled
:tags: app_pairing
:aliases: XP-18
:follows_from: RUL-app_paired_pushes_at_once, RUL-window_60_s_from_last_cause, RUL-xfer_bluetooth_off_after_done, RUL-good_push_no_sign

After the push that follows a pairing the window ends, and the X1's light with it.
:::

:::{rul} No push is tried until the phone is bonded with the X1
:id: RUL-app_unbonded_no_push
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

Until the phone is bonded with the X1 no push is tried.
:::

:::{rul} Nothing is recorded until the phone is bonded with the X1
:id: RUL-app_unbonded_no_record
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

Until the phone is bonded with the X1 nothing is recorded in the sync log, but a sync that could not start: without "Nearby
devices" ({need}`RUL-nearby_missing_told_hourly`), refused by Android, or with the pairing not found on the phone.
:::

:::{rul} Associated but not bonded, the X1's card says the pairing is not finished
:id: RUL-app_pairing_not_finished
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

Associated but not bonded — a PIN refused, a bond removed in Android's settings — the X1's card says that the pairing is
not finished, while "Nearby devices" is allowed and Bluetooth is on: without them the bond cannot be read.
:::

:::{rul} An unfinished pairing offers Type the PIN and Start over
:id: RUL-app_pairing_type_or_restart
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

The X1's card that says the pairing is not finished has *Type the PIN* and *Start over*.
:::

:::{rul} Pairing asks for Nearby devices first
:id: RUL-app_pairing_nearby_first
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

Pairing asks for Nearby devices first.
:::

:::{rul} A pairing that fails says why on its card
:id: RUL-app_pairing_failure_says_why
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

A pairing that fails says why on its card.
:::

:::{rul} Unpairing asks first
:id: RUL-app_unpairing_asks_first
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

Unpairing from the ⋮ menu asks first, saying what is forgotten and what stays; *Start over* on an unfinished pairing
({need}`RUL-app_pairing_type_or_restart`) does not ask.
:::

:::{rul} Unpairing in the app also removes Android's bond with the X1
:id: RUL-app_unpairing_removes_bond
:status: ruled
:verify: device
:tags: app_pairing
:aliases: XP-18

On Android 16 or higher, unpairing in the app also removes Android's bond with the X1: one step, none left in the phone's
Bluetooth settings. With Bluetooth off or Nearby devices not allowed Android cannot remove its bond, so the app does not
unpair and says what it needs.
:::

:::{rul} Before Android 16 the app says to forget the X1 in the phone's Bluetooth settings
:id: RUL-app_unpairing_bond_before_16
:status: ruled
:verify: device
:tags: app_pairing

Before Android 16 an app cannot remove Android's bond. Unpairing there needs neither Bluetooth on nor Nearby devices; the
question before it says that the X1 stays in the phone's Bluetooth settings, and a line after it, shown for a few seconds
as any other, says to forget it there.
:::

:::{con} After an unpairing the X1 keeps its own bond
:id: CON-app_unpairing_x1_keeps_bond
:status: ruled
:tags: app_pairing
:aliases: XP-18
:follows_from: RUL-pair_one_bond, RUL-pair_replaced_on_success_only

After an unpairing in the app the X1 keeps its own bond until a phone pairs with the PIN
({need}`RUL-pair_one_bond`).
:::

### The morning start in the app

```{needtable}
:tags: app_morning
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The morning start is a checkbox like the nag's
:id: RUL-app_morning_checkbox
:status: ruled
:verify: device
:tags: app_morning
:aliases: XP-31

The morning start: a checkbox like the nag's, "Morning start: **switch on** and sync" (*sync* by
{need}`RUL-app_one_word_sync`'s one word).
:::

:::{rul} The morning start's time is in the phone's local time
:id: RUL-app_morning_start_time
:status: ruled
:verify: required
:tags: app_morning
:aliases: XP-31

The morning start has a start time in the phone's local time.
:::

:::{rul} The morning start is for the next N days
:id: RUL-app_morning_days
:status: ruled
:verify: device
:tags: app_morning
:aliases: XP-31

The morning start has "for the next N days" (1–60, set with − and +).
:::

:::{rul} N counts the starts from the next one
:id: RUL-app_morning_days_from_next
:status: ruled
:verify: required
:tags: app_morning
:aliases: XP-31

The morning start's N counts the starts from the next one.
:::

:::{rul} Unticked, the morning start's card is the checkbox's line
:id: RUL-app_morning_unticked_line
:status: ruled
:verify: device
:tags: app_morning
:aliases: XP-31

Unticked, the morning start's card is the checkbox's line, and under it only what a change waits for
({need}`RUL-app_morning_change_waits`, {need}`RUL-app_morning_still_switches_on`).
:::

:::{rul} Ticked, the morning start's card opens
:id: RUL-app_morning_ticked_opens
:status: ruled
:verify: device
:tags: app_morning
:aliases: XP-31

Ticked, the morning start's card opens.
:::

:::{rul} Ticked, the card shows the next start and the last
:id: RUL-app_morning_next_and_last
:status: ruled
:verify: device
:tags: app_morning
:aliases: XP-31

Ticked, the morning start's card shows the next start and the last.
:::

:::{rul} Ticked, the card says it follows the phone's time zone
:id: RUL-app_morning_follows_zone
:status: ruled
:verify: device
:tags: app_morning
:aliases: XP-31

Ticked, the morning start's card says "follows the phone's time zone".
:::

:::{rul} The X1 is told the zone's next clock change ahead
:id: RUL-app_morning_change_told_ahead
:status: ruled
:verify: required
:tags: app_morning
:aliases: XP-31

For the morning start the X1 is told the zone's next clock change ahead.
:::

:::{con} The X1 keeps the start at the same local time through a clock change
:id: CON-app_morning_same_local_time
:status: ruled
:tags: app_morning
:aliases: XP-31
:follows_from: RUL-app_morning_change_told_ahead, RUL-start_keeps_local_time

The X1 keeps the morning start at the same local time through the zone's next clock change (`firmware.md`
{need}`RUL-start_keeps_local_time`).
:::

:::{rul} A change to the morning start says it reaches the X1 at its next sync
:id: RUL-app_morning_change_waits
:status: ruled
:verify: required
:tags: app_morning
:aliases: XP-31

Until a push has taken a change to the morning start — ticked or unticked — the card says "Reaches the X1 at its next sync".
:::

:::{rul} Unticked, the card says when the X1 still switches on
:id: RUL-app_morning_still_switches_on
:status: ruled
:verify: required
:tags: app_morning
:aliases: XP-31

Unticked, until a push has taken the change the morning start's card also says "Until then the X1 still switches on at
HH:MM" when what it holds is known.
:::

:::{rul} A push has taken the morning start once the X1 answered its header
:id: RUL-app_morning_taken_with_header
:status: ruled
:verify: device
:tags: app_morning

A push has taken a change to the morning start once the X1 has answered its header (`81`): the X1 keeps the schedule as it
takes the header, so a push that fails after that — its files, or the battery log cut short — has taken it all the same.
:::

:::{con} The X1 has the morning start at its next push
:id: CON-app_morning_sent_next_push
:status: ruled
:tags: app_morning
:aliases: XP-31
:follows_from: RUL-push_header_first, RUL-msg_01_morning_start

The X1 has the morning start at its next push ({need}`RUL-msg_01_morning_start`).
:::

:::{con} The X1 then switches itself on at each start
:id: CON-app_morning_x1_switches_on
:status: ruled
:tags: app_morning
:aliases: XP-31
:follows_from: RUL-morning_start_from_phone, RUL-one_alarm_the_next_start, RUL-alarm_switches_on

Once it has the morning start, the X1 switches itself on at each start (`firmware.md` {need}`RUL-alarm_switches_on`,
{need}`RUL-alarm_on_opens_window_only`, {need}`RUL-too_empty_stays_off`).
:::

:::{rul} A schedule past its last start is sent as off
:id: RUL-app_morning_past_sent_off
:status: ruled
:verify: required
:tags: app_morning
:aliases: XP-31

A morning start's schedule past its last start is sent as off.
:::

:::{rul} A push in the morning start's window shows as "at the morning start"
:id: RUL-app_morning_push_shown_as
:status: ruled
:verify: device
:tags: app_morning
:aliases: XP-31

A push in a window the morning start opened shows as "at the morning start", unless a newer cause came to the window before the
push, or the push failed before the X1 told the cause.
:::

### The battery at the last sync, and the warning

```{needtable}
:tags: app_chip
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A storage that refuses a write stops nothing
:id: RUL-app_storage_full_no_stop
:status: ruled
:verify: required
:tags: app_chip

When the phone's storage refuses a write (full, say) the app goes on: the push, the charge or the result that could not be
kept is left out, nothing kept before is lost, and the app does not stop.
:::

:::{rul} The X1's battery as last told is kept for good
:id: RUL-app_battery_last_told_kept
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

The X1's battery as its last push told it is kept for good, whatever the sync log drops.
:::

:::{rul} The battery card leads with the battery at the last sync
:id: RUL-app_chip_percent
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

The battery card leads with the X1's battery as its last push told it, under "At the last sync": the percent first. The
battery card is the battery's record: nothing on it changes between two pushes ({need}`RUL-app_card_leads_with_now`).
:::

:::{rul} The last sync's line shows the hours of logging left until the X1 switches off
:id: RUL-app_chip_hours
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

The last sync's line shows the hours of logging left then **until it switches off** ("until it dies").
:::

:::{rul} Under an hour left, the last sync's line says "empty"
:id: RUL-app_chip_empty
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

With under an hour of logging left the last sync's line says "empty" (nothing can be promised there).
:::

:::{rul} The hours left are the percent over the drain
:id: RUL-app_hours_percent_over_drain
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

The hours of logging left are the percent over the drain, both on the table in use, whose 0 % is the switch-off
(`firmware.md` {need}`RUL-table_percent_every_10_mv`, {need}`RUL-drain_from_the_app`).
:::

:::{rul} The last sync's line shows when the battery was read
:id: RUL-app_chip_when_read
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

The last sync's line shows when the battery was read.
:::

:::{rul} `~` stands before what the X1 does not know for sure
:id: RUL-app_estimate_tilde
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

`~` stands before what the X1 does not know for sure (a charge counted on the cable from an estimate, a drain not learnt:
"estimate"), on the X1's card, on the battery card and before a percent in the
charge's notifications; hours in the warning and in the notifications say "about".
:::

:::{rul} On the cable, the last sync's line says "charging" or "charged"
:id: RUL-app_chip_on_cable
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

On the cable the last sync's line says "charging" or "charged" in place of the hours.
:::

:::{rul} Under 12 h left, a red warning
:id: RUL-app_warning_under_12_h
:status: ruled
:verify: device
:tags: app_chip
:aliases: XP-32

Under **12 h** left, a long day, off the cable and read within a day, a red warning in words: "⚠ Charge the X1: about N h
of logging left (P % when)"; under an hour "empty" in place of the hours, and with a forecast under 20 °C "at −5 °C today" after
them.
:::

:::{rul} The warning's words carry it, not the red
:id: RUL-app_warning_in_words
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

The words carry the 12 h warning, not the red.
:::

:::{rul} The 12 h warning goes by the battery card's hours now
:id: RUL-app_warning_by_card_hours
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

The 12 h warning goes by the battery card's hours now — counted down while logging, held still while off.
:::

:::{rul} The 12 h warning goes by the cold's hours when there is a forecast
:id: RUL-app_warning_by_cold_hours
:status: ruled
:verify: required
:tags: app_chip
:aliases: XP-32

The 12 h warning goes by the cold's hours ({need}`RUL-cold_lowest_next_12_h`) when there is a forecast.
:::

### The battery card

```{needtable}
:tags: app_battery_card
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The X1's card tells what the X1 is doing now
:id: RUL-app_card_leads_with_now
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

The **X1's card** tells what the X1 is doing **now**, as far as the app can tell: it takes the X1 to be in the state its
last push told and lets the time run. It is the one card that changes between two pushes.
:::

:::{rul} After a push at the switch-off, the card says since when the X1 is off
:id: RUL-app_card_off_since
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

After a push at the switch-off ({need}`RUL-window_at_every_switch_off`), or any other push off the cable with the logger off, the
X1's card says "Off since 22:10 at 64 %", the time and the percent of that push.
:::

:::{rul} The card's hours count down only while logging
:id: RUL-app_card_counts_while_logging
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

On the X1's card no count-down while off, nor after an unplugging with the logger off: the hours count down only while
logging ({need}`RUL-msg_81_battery_flags`'s logging bit).
:::

:::{rul} The card's now is the hours left if logging since the last sync
:id: RUL-app_card_hours_left
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

The X1's card's now: "about 37 h left", and under it "until it switches off, if it has been logging since the last sync,
10:02" — the hours at the last push less the time since, the worst case, counted down by the app.
:::

:::{rul} The card's hours are set right at the next push
:id: RUL-app_card_hours_set_right
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

The hours the app counts down on the X1's card are set right at the next push.
:::

:::{rul} Under the last sync's battery, the level where the charging stopped
:id: RUL-app_card_unplugged_level
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

On the battery card, under the battery at the last sync, the level where the charging stopped: "Unplugged 21:34 at 81 % · about 49 h then".
:::

:::{rul} While logging, the card's percent is counted down beside the hours
:id: RUL-app_card_percent_now
:status: ruled
:verify: required
:tags: app_battery_card

While logging, the X1's card leads its now with the charge estimated now, before the hours: "~55 % · about 34 h left". It is the
percent of the last push less the drain over the time since, as if the X1 has been logging since, never under 0; the cold
changes the hours, not the percent.
:::

:::{rul} While logging, the cold's hours stand under the plain ones
:id: RUL-app_card_cold_hours
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

While logging, the cold's hours ({need}`RUL-cold_lowest_next_12_h`) stand on a line of their own under the plain ones on the X1's
card: "~55 % · about 49 h left", then "**41 h at −5 °C today**". The two lines are of one size, and the one to go by is
in bold: the cold's when there is one, else the plain.
:::

:::{rul} The cold's hours and the plain ones are both counted down
:id: RUL-app_card_cold_counted_down
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

On the X1's card the cold's hours and the plain ones are both counted down.
:::

:::{rul} At 20 °C or above, the plain hours alone
:id: RUL-app_card_plain_hours_alone
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

At 20 °C or above the X1's card shows the plain hours alone.
:::

:::{rul} Off or on the cable, neither the cold's hours nor the plain ones
:id: RUL-app_card_no_hours
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

Off or on the cable the X1's card shows neither the cold's hours nor the plain ones.
:::

:::{rul} The other hours stay plain
:id: RUL-app_other_hours_plain
:status: ruled
:verify: none
:omit_reason: says what is not done: the last sync's line's, the notifications', from full's and the health's functions take no temperature forecast at all, so no input could make a test fail
:tags: app_battery_card
:aliases: XP-32

The battery card's line at the last sync, the notifications, "from full" and the health stay plain, without the cold.
:::

:::{rul} The card's figures for information are small
:id: RUL-app_card_small_figures
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

Small on the battery card, for information: from full, the same hours over the years, the cycles, and the charge lost while
off.
:::

:::{rul} From full, the hours at the drain in use
:id: RUL-app_card_from_full
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

The battery card shows **from full**, its hours at the drain in use.
:::

:::{rul} From full comes with the date the battery was last measured
:id: RUL-app_card_last_measured
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

Beside from full, the battery card shows the date the battery was last measured and how long ago; "on a date not known" when the
log cannot date it, and with no table worked out "an estimate until the battery log has measured enough".
:::

:::{rul} The card says how to refresh the measure
:id: RUL-app_card_refresh_hint
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

Beside the date the battery was last measured, the battery card says "a day's logging at home before a trip refreshes it".
:::

:::{rul} The hours from full over the years, a line
:id: RUL-app_card_hours_over_years
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

The battery card shows the hours from full over the years, a line of one value a day it changed, worked out from the log
({need}`RUL-load_facts_from_log_alone`).
:::

:::{rul} The cycles, with the date they count from
:id: RUL-app_card_cycles
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

The battery card shows the cycles, with the date they count from when it is known: that of the first push that told this phone
the cycles, or an earlier one from a loaded file ({need}`RUL-load_earlier_cycles_date`).
:::

:::{rul} The charge lost a month while switched off
:id: RUL-app_card_while_off
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

The battery card shows **while off**, the charge lost a month while switched off (the self-discharge).
:::

:::{rul} The charge lost while off is each switch-off's against the next switch-on's
:id: RUL-app_while_off_reckoned
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

The charge lost while off is each switch-off's charge against the next switch-on's, both at rest and from the battery log,
both dated, with no cable, no gap and no line the X1 could not read between, over the newest two years.
:::

:::{rul} The charge lost while off is shown once 14 days off have been seen
:id: RUL-app_while_off_after_14_days
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

The charge lost a month while switched off is shown once 14 days off or more have been seen.
:::

:::{rul} The drain's days are kept two years
:id: RUL-app_drain_days_two_years
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

The drain's days are kept two years.
:::

:::{rul} The charges are kept two years
:id: RUL-app_charges_two_years
:status: ruled
:verify: required
:tags: app_battery_card
:aliases: XP-32

The charges are kept two years.
:::

:::{rul} With no battery told yet, the card shows what the log gives
:id: RUL-app_card_from_log_alone
:status: ruled
:verify: device
:tags: app_battery_card
:aliases: XP-32

With no battery told yet — logs loaded on a new phone — the battery card shows what the log gives, without *now*.
:::

### The notifications

```{needtable}
:tags: app_notifications
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A notification when a push fails, with the next step
:id: RUL-app_note_push_failed
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

A notification when a push fails, in plain words with the next step; a failure with no plain words of its own is told by its
technical text, with the same next step: to double-click the X1.
:::

:::{rul} The sync log adds a failure's technical text in brackets
:id: RUL-app_synclog_technical_text
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

To the plain words of a push that failed the sync log adds the technical text in brackets; a failure with no plain words of its
own shows the technical text alone.
:::

:::{rul} A silent notification while the push's foreground service runs
:id: RUL-app_note_service_silent
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

The silent notification Android requires shows while the push's foreground service runs, the push and up to 15 s after it
({need}`RUL-push_in_foreground_service`), longer while a late orbit download ({need}`RUL-late_download_finishes`) or the forecast
({need}`RUL-cold_forecast_after_push`) is still going.
:::

:::{rul} One notification for the X1's charge, updated in place
:id: RUL-app_note_one_per_charge
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

**One notification for the X1's charge**, a single one each charge updates in place.
:::

:::{rul} At the plug, a notification of when 80 % is reached
:id: RUL-app_note_at_plug
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

At the plug, the charge's notification: "X1 charging: 80 % at about 21:29" — "52 % at the plug · in 1 h 24"; plugged in at 80 % or
more, or with the charge before the plug not known, "X1 charging, at 85 %" with no time.
:::

:::{rul} The time of 80 % is from the charge before the plug and the charging rate
:id: RUL-app_note_80_estimate
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

The time of 80 % in the plug's notification is from the charge before the plug and the X1's charging rate
({need}`RUL-msg_81_charge_rate`).
:::

:::{rul} The plug's notification has a button "Nag off"
:id: RUL-app_note_plug_nag_off
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

The plug's notification has a button "Nag off" ({need}`RUL-app_nag_off_silences`) while the nag's checkbox is ticked.
:::

:::{rul} The plug's notification shows itself without a sound
:id: RUL-app_note_plug_no_sound
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

The plug's notification shows itself on the screen without a sound.
:::

:::{rul} At 80 %, told by the X1, a notification to unplug it
:id: RUL-app_note_at_80
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

At 80 %, told by the X1, the charge's notification: "X1 at 80 % — unplug it".
:::

:::{rul} The 80 % notification is silent in Do Not Disturb
:id: RUL-app_note_80_silent_dnd
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

The 80 % notification is **silent while the phone is in Do Not Disturb**.
:::

:::{rul} The 80 % notification has the button "Nag off"
:id: RUL-app_note_80_nag_off
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

The 80 % notification has the same button as the plug's, "Nag off" ({need}`RUL-app_nag_off_silences`), while the nag's checkbox is
ticked.
:::

:::{rul} A reminder of the phone's own when no word has come
:id: RUL-app_reminder
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

A reminder of the phone's own only if no word of 80 % or of the unplugging has come by 10 min after the estimate: "Unplug the
X1? It should be past 80 % (estimate from the plug; the X1 is out of reach)".
:::

:::{rul} The phone's own reminder comes once
:id: RUL-app_reminder_once
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

The phone's own reminder comes once.
:::

:::{rul} No reminder while the nag checkbox is unticked
:id: RUL-app_reminder_not_unticked
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

The phone's own reminder does not come while the nag checkbox is unticked.
:::

:::{rul} No reminder with the logger on
:id: RUL-app_reminder_not_logging
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

No reminder of the phone's own when the X1 is plugged in with the logger on, or a push tells it on the cable with the logger
on, since it then asks for nothing at 80 %.
:::

:::{rul} The logger off again does not bring the reminder back
:id: RUL-app_reminder_not_back
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

The logger off again does not bring the phone's own reminder back.
:::

:::{rul} The reminder is set again after the phone restarts
:id: RUL-app_reminder_after_restart
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

The phone's own reminder is set again after the phone restarts.
:::

:::{rul} At the unplugging, a notification of the charge's result
:id: RUL-app_note_unplugged
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

At the unplugging, the charge's notification: "X1 unplugged at 81 % · about 49 h of logging" — "52 → 81 % in 1 h 29 · 5 min
past 80 % · +0.29 cycles": the level where the charging stopped, as a percent and as the hours of
{need}`RUL-app_card_unplugged_level`, "empty" under an hour; the time past 80 % and the cycles only when there are any. None when
the unplugging is first told 12 h or more after it, or by a switch-off's push.
:::

:::{rul} The unplugging's notification is silent
:id: RUL-app_note_unplugged_silent
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

The unplugging's notification is silent.
:::

:::{rul} A push that tells the X1 is off the cable removes a charging notification
:id: RUL-app_note_removed_off_cable
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

Any push that tells the X1 is off the cable removes a charging notification still up.
:::

:::{rul} The unpairing removes a charging notification
:id: RUL-app_note_removed_unpairing
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

The unpairing removes a charging notification still up.
:::

:::{rul} The asks past 80 % notify nothing
:id: RUL-app_note_asks_nothing
:status: ruled
:verify: device
:tags: app_notifications
:aliases: XP-19

The asks every 10 min past 80 % notify nothing.
:::

:::{rul} No cycles in a notification but the unplugging's
:id: RUL-app_note_no_cycles
:status: ruled
:verify: required
:tags: app_notifications
:aliases: XP-19

No cycles in a notification but the unplugging's (not important).
:::

### The nag's checkbox

```{needtable}
:tags: app_nag
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A checkbox "Charge: nag when over 80 %"
:id: RUL-app_nag_checkbox
:status: ruled
:verify: device
:tags: app_nag
:aliases: XP-33, XP-32

**"Charge: nag when over 80 %"**, a checkbox in the app (*nag* emphasised).
:::

:::{rul} The nag's checkbox is ticked by default
:id: RUL-app_nag_default_ticked
:status: ruled
:verify: required
:tags: app_nag
:aliases: XP-33

The nag's checkbox is ticked by default.
:::

:::{rul} Unticked, the X1 makes no noise past 80 %
:id: RUL-app_nag_off_silences
:status: ruled
:verify: required
:tags: app_nag
:aliases: XP-33

With the nag's checkbox unticked — in the app, or by the button "Nag off" on the charge's notifications — the X1 makes no
noise past 80 % ({need}`RUL-app_nag_sent_next_window`).
:::

:::{con} Unticked, the X1's fast red light stays
:id: CON-app_nag_off_light_stays
:status: ruled
:tags: app_nag
:aliases: XP-33
:follows_from: RUL-nag_light_always, RUL-full_green_with_nag_off

With the nag's checkbox unticked the X1's fast red light past 80 % stays, until full (`firmware.md`
{need}`RUL-full_green_with_nag_off`).
:::

:::{rul} The nag's checkbox ticks itself again when the X1 is full or unplugged
:id: RUL-app_nag_ticks_itself
:status: ruled
:verify: required
:tags: app_nag
:aliases: XP-33

The nag's checkbox stays unticked until a push tells the X1 is full — by its own mark ({need}`RUL-msg_81_battery_flags`) — or
unplugged, whichever first, and then ticks itself again. Unplugged is told by the unplugging's push, by a later one that says
when it was unplugged, or, when the X1 no longer says when, by its being off the cable after a charge the phone held as under
way when the box was unticked. Unticked while no charge was under way, it stays for the next.
:::

:::{rul} Off the cable, the charge the phone held as under way is over
:id: RUL-app_charge_over_off_cable
:status: ruled
:verify: required
:tags: app_nag

A push that tells the X1 off the cable ends the charge the phone held as under way, whether or not its unplugging was heard
of: a nag unticked after it is for the next charge, and stays unticked until that one ends
({need}`RUL-app_nag_ticks_itself`).
:::

:::{rul} Unticked, the nag's card says which charge it is off for
:id: RUL-app_nag_unticked_line
:status: ruled
:verify: required
:tags: app_nag

While the nag's checkbox is unticked a line under it says which charge it is off for and when it comes back
({need}`RUL-app_nag_ticks_itself`): with the X1 on the cable at its last push, "Off for this charge. It ticks itself again when
the X1 is full or unplugged."; else "Off for the next charge. It ticks itself again when that charge ends."
:::

:::{rul} The nag's checkbox reaches the X1 at its next window on the cable
:id: RUL-app_nag_sent_next_window
:status: ruled
:verify: device
:tags: app_nag
:aliases: XP-33

The nag's checkbox reaches the X1 at its next window on the cable — the plug's, the 80 % one, an ask, full's, a double click's.
:::

:::{rul} Unticked past 80 % with no sync since, the app says to double-click
:id: RUL-app_nag_double_click_to_send
:status: ruled
:verify: device
:tags: app_nag
:aliases: XP-33

With the nag's checkbox unticked after the X1's last sync told it charging past 80 %, and until the next one, the app says
"Double-click the X1 to send it".
:::

### The battery log in the app

```{needtable}
:tags: app_battery_log
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} At every push the X1 sends the battery log's lines the app lacks
:id: RUL-app_log_lines_lacked
:status: ruled
:verify: device
:tags: app_battery_log
:aliases: XP-34

At every push, after the orbit files (they matter first), the X1 sends the battery log's lines the header says the app lacks.
:::

:::{rul} The app keeps the battery log's lines for good
:id: RUL-app_log_kept_for_good
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The app keeps the battery log's lines for good.
:::

:::{rul} The app checks each log message's CRC-16
:id: RUL-app_log_checks_crc16
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The app checks the CRC-16 of every message of the battery log.
:::

:::{rul} The app checks each log line's CRC-8
:id: RUL-app_log_checks_crc8
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The app checks the CRC-8 of each line in a message of the battery log.
:::

:::{rul} The app checks that a log message's position follows the last
:id: RUL-app_log_checks_position
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The app checks that the position of every message of the battery log follows the last.
:::

:::{rul} The app sends its receipt only once the lines are written
:id: RUL-app_log_stored_then_receipt
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

**Every message is checked and confirmed**: the app writes the battery log's lines to its files ({need}`RUL-app_log_file_per_id`), and only then sends its
receipt.
:::

:::{rul} A receipt after every 8 log messages and after the last
:id: RUL-app_log_receipt_every_8
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The app sends its receipt for the battery log after every 8 messages and after the last.
:::

:::{rul} A receipt at once when a log message is wrong or missing
:id: RUL-app_log_receipt_at_once
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The app sends its receipt for the battery log at once when a message is wrong or a later one shows one missing, once until a right
one comes.
:::

:::{rul} The X1 goes on from the log position confirmed
:id: RUL-app_log_goes_on_confirmed
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The X1 goes on with the battery log from the position confirmed, so what was lost or damaged is sent again.
:::

:::{rul} Without receipts or progress the X1 stops sending the log
:id: RUL-app_log_x1_stops
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

No receipt for the battery log within 2 s, or three without progress, and the X1 stops.
:::

:::{rul} The X1 says done only once the last log line is confirmed
:id: RUL-app_log_done_when_confirmed
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The X1 says done only once the battery log's last line is confirmed.
:::

:::{rul} A log cut short fails the push for the log alone
:id: RUL-app_log_fails_alone
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

When the battery log's last line is not confirmed the push is shown as failed for the log alone, the orbits taken staying
taken; cut before the log's first message has come, the whole push is shown as failed.
:::

:::{rul} The X1 deletes nothing on a log receipt
:id: RUL-app_log_x1_deletes_nothing
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The X1 deletes nothing on a receipt for the battery log.
:::

:::{rul} The X1 remembers no log receipt
:id: RUL-app_log_x1_remembers_none
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The X1 remembers no receipt for the battery log: a link lost midway keeps what was stored, and the next push's header says
where to go on.
:::

:::{rul} The X1's oldest line past what the app lacks: it sends from the oldest
:id: RUL-app_log_from_oldest
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

If the X1's oldest line is past what the app lacks, it sends the battery log from the oldest.
:::

:::{rul} The app marks the gap
:id: RUL-app_log_gap_marked
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

When the X1's oldest line is past what the app lacks, the app **marks the gap**.
:::

:::{rul} With another log id, the X1 sends from the oldest
:id: RUL-app_log_another_id
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

With another id than the app's header names the X1 sends the battery log from the oldest: the same X1's log emptied or loaded, its
battery the same. So it does when the position the header names is past the log's end.
:::

:::{rul} A log line already held is not kept twice
:id: RUL-app_log_line_not_twice
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

A line of the battery log already held is not kept twice.
:::

:::{rul} Another log line in a held one's place is kept beside it
:id: RUL-app_log_other_line_beside
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

Another line in the place of a line of the battery log already held (the X1 lost its newest and wrote on) is kept beside it. So is
one that a loaded file holds in the place of a line held. A line the X1 could not read is no other line: the readable one
stands in its place, whichever came first.
:::

:::{rul} The battery log is kept as it came
:id: RUL-app_log_kept_as_it_came
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The app keeps the battery log as it came.
:::

:::{rul} A file for each log id
:id: RUL-app_log_file_per_id
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The app keeps the battery log in a file for each log id, and begins another under the same id for a line that comes in a held one's
place ({need}`RUL-app_log_other_line_beside`).
:::

:::{rul} The battery log is kept on the phone alone
:id: RUL-app_log_on_phone_alone
:status: ruled
:verify: none
:omit_reason: What is not done: the app has no code that sends the log anywhere, only the export the user asks for, and Android's backup is off in the manifest
:tags: app_battery_log
:aliases: XP-34

The app keeps the battery log on the phone alone.
:::

:::{rul} Every battery log is exported at once
:id: RUL-app_log_export_all
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

**Exported all at once**: every battery log of every X1 ever paired with the phone ({need}`RUL-own_log_apart`), in one CSV
by Android's share sheet.
:::

:::{rul} The export marks loaded lines and gaps
:id: RUL-app_log_export_marks
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

In the export of the battery logs loaded lines and gaps are marked.
:::

:::{rul} The export's first column is the X1's Bluetooth address
:id: RUL-app_log_export_address
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The first column of the battery logs' export is the X1's Bluetooth address, so that each record is matched to its X1.
:::

:::{rul} An X1 whose address is not known yet is left out of the export
:id: RUL-app_log_export_no_address
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

An X1 whose address is not known yet is left out of the battery logs' export.
:::

:::{rul} The export is also the file that is loaded back
:id: RUL-app_log_export_loaded_back
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

The battery logs' export is also the file that is loaded back.
:::

:::{rul} A boot is never dated across a gap or an unreadable line
:id: RUL-app_log_boot_dating
:status: ruled
:verify: required
:tags: app_battery_log
:aliases: XP-34

A boot is never dated across a gap or a line the X1 could not read: the lines after one are dated only by a boot line or an
anchor among them.
:::

### The battery table worked out in the app

```{needtable}
:tags: app_table
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The battery table is always worked out from the whole log
:id: RUL-app_table_from_whole_log
:status: ruled
:verify: device
:tags: app_table
:aliases: XP-35

**The battery table, always worked out from the log**: after every sync, after a load ({need}`RUL-load_worked_out_again`)
and when the app opens, the app works the table out again from the whole log.
:::

:::{rul} The battery table has no menu entry and nothing to apply
:id: RUL-app_table_no_menu_entry
:status: ruled
:verify: device
:tags: app_table
:aliases: XP-35

For the battery table there is no menu entry, nothing to apply.
:::

:::{rul} Each 10 mV step is the average of its last 10 crossings
:id: RUL-app_table_step_average
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

**Each 10 mV step** of the battery table from 3.30 V is the average of its last 10 crossings, fewer if there are fewer.
:::

:::{rul} No crossing older than 90 days before the newest
:id: RUL-app_table_90_days
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

None of the crossings averaged for a step is older than **90 days** before the newest crossing of any step (the ageing
within them is small).
:::

:::{rul} A crossing is the hours of logging from one step to the next
:id: RUL-app_table_crossing
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

A crossing is the hours of logging, off the cable, from one step to the next.
:::

:::{rul} Switched-off time is not counted in a crossing
:id: RUL-app_table_off_not_counted
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

In a crossing switched-off time is not counted.
:::

:::{rul} A switch-off between two steps does not end a crossing
:id: RUL-app_table_off_within_crossing
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

A switch-off between two steps does not end a crossing.
:::

:::{rul} A crossing is dated by the end of its discharge
:id: RUL-app_table_crossing_dated
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

A crossing is dated by the end of its discharge. A discharge the log cannot date takes the date of the one before it, the
first ones that of the first dated.
:::

:::{rul} A gap or an unreadable line ends the discharge
:id: RUL-app_table_gap_ends_discharge
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

A gap in the log, or a line the X1 could not read, ends the discharge: what happened there is not known.
:::

:::{rul} The voltages of the first 30 min are not used
:id: RUL-app_table_settling
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

**Settling**: the voltages of the first **30 min** after an unplugging or a switch-on are not used.
:::

:::{rul} The time of the settling counts
:id: RUL-app_table_settling_time
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

The time of the first 30 min after an unplugging or a switch-on counts, though their voltages are not used.
:::

:::{rul} A last session too short to settle is used
:id: RUL-app_table_last_session_used
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

The exception to the settling is the session, begun by a switch-on and not by an unplugging while on, in which the X1
switches itself off below 3.30 V before it has settled: its readings since the switch-on are used.
:::

:::{rul} The table's top is the first settled voltage of the newest discharge from full
:id: RUL-app_table_top
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

The battery table's top is the first settled voltage of the newest discharge from full that settled within its first hour of
logging (a line comes only every 10 mV), at about 99 %.
:::

:::{rul} Anything above the table's top reads 100 %
:id: RUL-app_table_above_top
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

Anything above the battery table's top reads 100 %, on the X1 from the next 10 mV step at the latest.
:::

:::{rul} The hours from full to the top are a step like the others
:id: RUL-app_table_full_to_top
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

The hours from full to the battery table's top are a step like the others.
:::

:::{rul} With no discharge that gives a top, the table is made as with none from full
:id: RUL-app_table_no_top
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

With no discharge from full that settled within its first hour of logging the battery table is made as with none from full.
:::

:::{rul} A step with only older crossings keeps its newest, scaled
:id: RUL-app_table_older_scaled
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

**A step with only older crossings** keeps its newest, scaled by how the steps crossed since have changed; not scaled when
the steps that can be compared hold less than 10 % of a new X1's hours.
:::

:::{rul} A step never crossed takes its share from a new X1's
:id: RUL-app_table_never_crossed
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

**A step never crossed** takes its share from a new X1's (`firmware.md` {need}`RUL-table_of_a_new_x1`), scaled to the
steps measured.
:::

:::{rul} A step never crossed is called estimated
:id: RUL-app_table_step_estimated
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

A step of the battery table never crossed is called estimated.
:::

:::{rul} With less than 10 % measured, no table is worked out
:id: RUL-app_table_least_measured
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

With less than 10 % of a new X1's charge measured, no battery table is worked out.
:::

:::{rul} Each crossing is brought to 20 °C
:id: RUL-app_table_cold
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

**The cold**: each crossing is brought to 20 °C by {need}`RUL-cold_factor_table`'s factors, at the temperature the X1 logged.
:::

:::{rul} The table's total is the hours from full to the switch-off
:id: RUL-app_table_total_hours
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

The battery table's total hours are from full to the switch-off.
:::

:::{rul} Each step's percent is the hours still to come from it over the total
:id: RUL-app_table_percent
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

Each step's percent in the battery table is the hours still to come from it, as a share of the total hours
({need}`RUL-app_table_total_hours`).
:::

:::{rul} The drain is 100 % over the total hours
:id: RUL-app_table_drain
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

The drain is 100 % over the battery table's total hours.
:::

:::{con} The X1 has the table at the next sync
:id: CON-app_table_sent_next_sync
:status: ruled
:tags: app_table
:aliases: XP-35
:follows_from: RUL-app_table_from_whole_log, RUL-msg_04_when_sent

**The X1 has the battery table at the next sync** ({need}`RUL-app_table_leaves_others`).
:::

:::{rul} A full run is from full to the switch-off with no cable between
:id: RUL-app_full_run
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

**A full run** is from full to the switch-off with no cable between, in one go or over days.
:::

:::{rul} The X1's own switch-off below 3.30 V ends a full run
:id: RUL-app_full_run_end
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

The X1's own switch-off below 3.30 V ends a full run, whatever the settling.
:::

:::{rul} A full run the log cannot date is one all the same
:id: RUL-app_full_run_undated
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

A full run the log cannot date is a full run all the same, shown as "date not known".
:::

:::{rul} One full run, once, for a new X1 or another user's
:id: RUL-app_full_run_once
:status: ruled
:verify: none
:omit_reason: something a person does with a new X1
:tags: app_table
:aliases: XP-35

For a new X1, or another user's: one full run, once.
:::

:::{rul} The hours are marked `~` until every step has been measured
:id: RUL-app_table_hours_tilde
:status: ruled
:verify: device
:tags: app_table
:aliases: XP-35

Until every step of the battery table has been measured, the hours on the X1's card and the battery card are marked `~`
({need}`RUL-app_estimate_tilde`).
:::

:::{rul} A phone with estimated steps leaves alone a table it did not give
:id: RUL-app_table_leaves_others
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

A phone whose log leaves steps estimated leaves alone a table it did not give, another phone's or its own from before a
reinstallation — until logs with new lines were loaded there.
:::

:::{rul} The phone knows as its own the last 64 tables it gave the X1
:id: RUL-app_table_own_64
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

The phone knows as its own the last 64 tables it gave the X1.
:::

:::{rul} A table given is the phone's own from when the X1 said it uses it
:id: RUL-app_table_own_when_used
:status: ruled
:verify: required
:tags: app_table
:aliases: XP-35

The phone knows each table it gave the X1 as its own from when the X1 said it uses it: at a start the X1 goes back to the
table it kept ({need}`RUL-table_kept_in_flash`), which may be an older one of the same phone's.
:::

:::{con} How far apart the log's lines are near full
:id: CON-log_lines_apart_near_full
:status: ruled
:tags: app_table
:follows_from: RUL-app_table_top, RUL-log_line_voltage_step

Near full, the battery log's lines, one every 10 mV, are some 20 to 40 min apart.
:::

:::{con} The table's ends age with its middle
:id: CON-table_ends_age_with_middle
:status: ruled
:tags: app_table
:follows_from: RUL-app_table_older_scaled, RUL-app_table_90_days

A step with only older crossings being scaled by how the others have changed, the table's ends age with the middle until a full run
measures them again.
:::

### The battery's health

```{needtable}
:tags: app_health
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The battery's health is a percent of a new cell's 1100 mAh
:id: RUL-app_health_percent
:status: ruled
:verify: required
:tags: app_health
:aliases: XP-37

**The battery's health**, in the battery card: "about 92 % of a new cell's 1100 mAh" — the table's hours times the logging's
draw, over the declared 1100 mAh.
:::

:::{rul} The health says "partly estimated" when steps were
:id: RUL-app_health_partly_estimated
:status: ruled
:verify: required
:tags: app_health
:aliases: XP-37

The battery's health says "partly estimated" when steps of the table were.
:::

:::{rul} The health is not an age in years
:id: RUL-app_health_not_an_age
:status: ruled
:verify: none
:omit_reason: says what the figure is not; the percent itself is RUL-app_health_percent
:tags: app_health
:aliases: XP-37

The battery's health is a percent, not an age in years.
:::

:::{rul} The health's draw is a constant, 20.4 mA
:id: RUL-app_health_draw
:status: ruled
:verify: required
:tags: app_health
:aliases: XP-37

The draw in the battery's health is a constant, 20.4 mA: the 1098 mAh metered into a new X1 over its 53.7 h from full.
:::

:::{rul} Under the health, which table the X1 uses or is to have
:id: RUL-app_health_table_in_use
:status: ruled
:verify: required
:tags: app_health
:aliases: XP-37

Under the battery's health: which table the X1 uses, or the one that reaches it at its next sync.
:::

:::{rul} Under the health, the date of the last full run
:id: RUL-app_health_last_full_run
:status: ruled
:verify: required
:tags: app_health
:aliases: XP-37

Under the battery's health: the date of the last full run, or that there was none.
:::

:::{rul} Under the health, which voltages are still estimated
:id: RUL-app_health_voltages_estimated
:status: ruled
:verify: required
:tags: app_health
:aliases: XP-37

Under the battery's health: which voltages are still estimated, the first four ranges and how many more there are.
:::

:::{con} An error in the constant draw moves the health by as much
:id: CON-draw_error_moves_health
:status: ruled
:tags: app_health
:follows_from: RUL-app_health_percent, RUL-app_health_draw

An error in the constant draw moves the health by as much, so a new cell may read a little under or over 100 %.
:::

### How to

```{needtable}
:tags: app_howto
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} How to: how the app and the X1 work, read in the app
:id: RUL-app_howto_in_app
:status: ruled
:verify: device
:tags: app_howto
:aliases: XP-38

**How to**: how the app and the X1 work, read in the app.
:::

:::{rul} The how-to is read with no network
:id: RUL-app_howto_no_network
:status: ruled
:verify: device
:tags: app_howto
:aliases: XP-38

The how-to is read with no network.
:::

:::{rul} The how-to's sections each open at a tap
:id: RUL-app_howto_sections
:status: ruled
:verify: device
:tags: app_howto
:aliases: XP-38

The how-to's sections, each opening at a tap, are, in this order: Start here, The button, The lights, The vibrations and the
beeps, Syncing, The battery, The tracks, What leaves the phone, The protocol.
:::

:::{rul} How to, Start here
:id: RUL-app_howto_start_here
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

**Start here**: what the app needs of Android, pairing (the cable, the PIN's file on the drive, a PIN that changes at every
try), the first sync, the first full run, and the logs kept through a change of phone.
:::

:::{rul} How to, The button
:id: RUL-app_howto_button
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

**The button**: hold, short press, double click, held while the cable goes in.
:::

:::{rul} How to, The lights: every light, its count and pace in words
:id: RUL-app_howto_lights
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

**The lights**: every state of the X1's light (`firmware.md`, *The light and the vibrations*, from
{need}`RUL-first_state_that_applies` on), the sync's ({need}`RUL-push_light_replaces`, the switch-off's own among them) and the
charge's pulses ({need}`RUL-charge_as_slow_pulses`), each with its count and pace **in words**.
:::

:::{rul} How to, The lights: a small moving picture of each pattern
:id: RUL-app_howto_light_pictures
:status: ruled
:verify: device
:tags: app_howto
:aliases: XP-38

Each light in the how-to has a small moving picture of its pattern.
:::

:::{rul} How to, The lights: never by colour alone
:id: RUL-app_howto_lights_not_colour
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

The how-to never tells a light by colour alone.
:::

:::{rul} How to, The vibrations and the beeps: each count and what it says
:id: RUL-app_howto_vibrations_beeps
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

**The vibrations and the beeps**: each count and what it says.
:::

:::{rul} How to, The vibrations and the beeps: the nag
:id: RUL-app_howto_nag
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

In the how-to's vibrations and beeps: the nag, when it sounds and how to stop it.
:::

:::{rul} How to, Syncing: what opens a window, and its 60 s
:id: RUL-app_howto_sync_windows
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

**Syncing**: what opens a window (switch-on and off, double click, cable in and out, full, 80 % and every 10 min past it, the
morning start), its 60 s.
:::

:::{rul} How to, Syncing: what goes each way
:id: RUL-app_howto_sync_each_way
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

In the how-to's syncing: what goes each way — to the X1 the time, the rounded position, the orbits, the table, the charging curve, the
morning start, the nag's leave; from it the battery and its log.
:::

:::{rul} How to, Syncing: what a failed sync looks like
:id: RUL-app_howto_sync_failed
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

In the how-to's syncing: what a failed sync looks like.
:::

:::{rul} How to, The battery
:id: RUL-app_howto_battery
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

**The battery**: 20–80 %, the hours left, how the table is worked out, the full run and when to do it, the health, the logs.
:::

:::{rul} How to, The tracks
:id: RUL-app_howto_tracks
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

**The tracks**: copied by the cable only; the drive's files; what is dropped when it is full.
:::

:::{rul} How to, What leaves the phone
:id: RUL-app_howto_leaves_phone
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

**What leaves the phone**: MediaTek's orbit files fetched; the position, rounded to about 10 km, to the X1 and to Open-Meteo,
which by its own terms keeps its server's logs, places among them, for 90 days.
:::

:::{rul} How to, What leaves the phone: Open-Meteo's credit
:id: RUL-app_howto_open_meteo_credit
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

In the how-to's what leaves the phone: "Weather data by Open-Meteo.com", with its link, as its licence (CC BY 4.0) asks.
:::

:::{rul} How to, The protocol
:id: RUL-app_howto_protocol
:status: ruled
:verify: required
:tags: app_howto
:aliases: XP-38

**The protocol**, for the curious: the messages and their versions ({need}`RUL-push_header_first`,
{need}`RUL-msg_version_4_only`, {need}`RUL-xfer_result_for_each_file`).
:::

:::{rul} The how-to says nothing the two SPECs contradict
:id: RUL-app_howto_says_the_specs
:status: ruled
:verify: none
:omit_reason: a comparison of prose with prose, made by a person reading; the parts a test can hold are asserted (HowToTest.kt:19, 48, 101, 110: the lights' times, the counts, the vibrations, the messages)
:tags: app_howto
:aliases: XP-38

The how-to's text says what the two SPECs say, and beside it only advice and detail that they do not contradict.
:::

:::{rul} A change the how-to tells of changes it in the same commit
:id: RUL-app_howto_same_commit
:status: ruled
:verify: none
:omit_reason: a rule for whoever makes the change; HowToTest.kt:19 fails when a light's pattern changes in the firmware and not in the app, but cannot see the text's commit
:tags: app_howto
:aliases: XP-38

A change to a light, beep, vibration, window or message changes the how-to's text in the same commit.
:::

:::{rul} Before each release the how-to is read against the SPEC
:id: RUL-app_howto_read_at_release
:status: ruled
:verify: none
:omit_reason: a reading that a person does before each release
:tags: app_howto
:aliases: XP-38

Before each release the how-to's text is read against `firmware.md`'s *The light and the vibrations*,
{need}`RUL-charge_as_slow_pulses`, {need}`RUL-nag_until_unplugging` and {need}`RUL-msg_version_4_only`.
:::

### The hours left in the cold

```{needtable}
:tags: data_cold
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} After each push that reached the X1 the app asks for the forecast
:id: RUL-cold_forecast_after_push
:status: ruled
:verify: device
:tags: data_cold
:aliases: XP-39

After each push that reached the X1 (the push comes first) the app asks Open-Meteo for the place's hourly temperatures.
:::

:::{rul} Once answered, the forecast is not asked for again within the hour
:id: RUL-cold_asked_once_an_hour
:status: ruled
:verify: required
:tags: data_cold
:aliases: XP-39

The app asks Open-Meteo at most once an hour, counted from the last request it answered: one with no answer is made again
after the next push.
:::

:::{rul} The hours left in the cold go by the lowest forecast of the next 12 h
:id: RUL-cold_lowest_next_12_h
:status: ruled
:verify: required
:tags: data_cold
:aliases: XP-39

The app works out the hours left in the cold at **the lowest forecast of the next 12 h**.
:::

:::{rul} The hours are multiplied by the factor of the lowest forecast
:id: RUL-cold_factor_table
:status: ruled
:verify: required
:tags: data_cold
:aliases: XP-39

The hours left are multiplied by the lowest forecast's factor:

| lowest forecast | 20 °C and above | 10 °C | 0 °C | −10 °C |
|---|---|---|---|---|
| the hours times | 1 | 0.95 | 0.9 | 0.8 |
:::

:::{rul} Between the table's temperatures the factor runs straight
:id: RUL-cold_factor_straight_between
:status: ruled
:verify: required
:tags: data_cold
:aliases: XP-39

Between the temperatures of {need}`RUL-cold_factor_table` the factor runs straight.
:::

:::{rul} Below −10 °C the factor is 0.01 less a degree
:id: RUL-cold_factor_below_minus_10
:status: ruled
:verify: required
:tags: data_cold
:aliases: XP-39

Below −10 °C the factor is 0.01 less a degree, the slope before it.
:::

:::{rul} The air's temperature is taken as the X1's own
:id: RUL-cold_air_taken_as_x1
:status: ruled
:verify: none
:omit_reason: an assumption of the model and its reason; no code carries it but the lowest forecast going into the factor unchanged
:tags: data_cold
:aliases: XP-39

The hours left in the cold are conservative, not precise: the air's temperature is taken as the X1's own.
:::

:::{rul} 24 h of forecast are kept
:id: RUL-cold_24_h_kept
:status: ruled
:verify: required
:tags: data_cold
:aliases: XP-39

**24 h of forecast are kept**, so the 12 h ahead are counted from now, not from the sync.
:::

:::{rul} With fewer than 12 h of forecast left, the card says "no forecast"
:id: RUL-cold_no_forecast_under_12_h
:status: ruled
:verify: device
:tags: data_cold
:aliases: XP-39

Once fewer than 12 h of forecast are left, the battery card says "no forecast" under the hours left, when it shows them
({need}`RUL-app_card_no_hours`).
:::

:::{rul} The forecast's place is the one of the push
:id: RUL-cold_place_of_push
:status: ruled
:verify: device
:tags: data_cold
:aliases: XP-39

**The place** of the forecast is the one of the push, rounded to 0.1° on the phone ({need}`RUL-position_rounded_before_leaving`).
:::

:::{rul} With no new forecast to be had, the one held serves while it lasts
:id: RUL-cold_held_forecast_serves
:status: ruled
:verify: required
:tags: data_cold
:aliases: XP-39

No place, no network or no answer in 10 s: the forecast held serves while it lasts, then "no forecast".
:::

:::{rul} The forecast is not corrected for height
:id: RUL-cold_height_not_corrected
:status: ruled
:verify: none
:omit_reason: says what is not done
:tags: data_cold
:aliases: XP-39

The forecast is for the rounded place's own height; a mountain above it is colder. Not corrected.
:::

:::{con} The battery table is that of 20 °C, so the cold is not counted twice
:id: CON-cold_not_counted_twice
:status: ruled
:tags: data_cold
:aliases: XP-39
:follows_from: RUL-app_table_cold, RUL-cold_factor_table

The table is that of 20 °C: a crossing in the cold is brought to it ({need}`RUL-app_table_cold`), so the cold is
not counted twice.
:::

:::{rul} The X1 is told nothing of the cold's hours
:id: RUL-cold_x1_told_nothing
:status: ruled
:verify: none
:omit_reason: says what is not done; no message has a field for it (the header's bytes are asserted whole, CoreTest.kt:65)
:tags: data_cold
:aliases: XP-39

The X1 is told nothing of the hours left in the cold: it shows percents, not hours.
:::

:::{rul} The forecast's request tells nothing of the phone but its rounded place
:id: RUL-cold_request_user_agent
:status: ruled
:verify: required
:tags: data_cold
:aliases: XP-39

The forecast's request carries a fixed `User-Agent`, `X1Sync`: nothing of the phone but its rounded place
({need}`RUL-cold_place_of_push`).
:::

### Each X1's own data

```{needtable}
:tags: data_own
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The app knows an X1 by its Bluetooth address
:id: RUL-own_known_by_address
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

The app knows an X1 by its Bluetooth address, fixed in its chip.
:::

:::{rul} Each X1's battery log is kept apart, with all worked out from it
:id: RUL-own_log_apart
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

For each X1 the app keeps apart the battery log and all that is worked out from it.
:::

:::{rul} Each X1's charges and cycles are kept apart
:id: RUL-own_charges_apart
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

For each X1 the app keeps apart the charges and cycles.
:::

:::{rul} Each X1's times switched off are kept apart
:id: RUL-own_times_off_apart
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

For each X1 the app keeps apart the times switched off.
:::

:::{rul} Each X1's sync log is kept apart
:id: RUL-own_sync_log_apart
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

For each X1 the app keeps apart the sync log.
:::

:::{rul} Unpairing deletes none of an X1's own data
:id: RUL-own_unpairing_deletes_none
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

Unpairing deletes none of the data kept apart for an X1.
:::

:::{con} The same X1 paired again finds its data
:id: CON-own_found_when_paired_again
:status: ruled
:tags: data_own
:aliases: XP-40
:follows_from: RUL-own_known_by_address, RUL-own_log_apart, RUL-own_unpairing_deletes_none

The same X1 paired again finds its data, whatever was paired in between and whatever its log's id.
:::

:::{con} Another X1 starts empty
:id: CON-own_another_starts_empty
:status: ruled
:tags: data_own
:aliases: XP-40
:follows_from: RUL-own_known_by_address, RUL-own_log_apart, RUL-own_charges_apart, RUL-load_lines_to_own_x1

Another X1 starts empty, but for logs loaded for it before ({need}`RUL-load_lines_to_own_x1`).
:::

:::{rul} The X1's card shows its address
:id: RUL-own_address_on_card
:status: ruled
:verify: device
:tags: data_own
:aliases: XP-40

The X1's card shows the address.
:::

:::{rul} The nag's setting is one for all X1s
:id: RUL-own_nag_one_for_all
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

The nag is the user's setting, not the X1's: one for all.
:::

:::{rul} The morning start's setting is one for all X1s
:id: RUL-own_morning_start_one_for_all
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

The morning start is the user's setting, not the X1's: one for all.
:::

:::{rul} At the unpairing the app forgets only what the next push tells again, and the charge under way
:id: RUL-own_unpairing_forgets_only
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

At the unpairing the app forgets only which orbits the X1 holds, when it was last seen and last pushed to, and which
table and charging curve it uses: the next push tells them again. It also drops the charge under way, with the phone's own
reminder ({need}`RUL-app_reminder`).
:::

:::{rul} Which tables this phone gave the X1 stays at the unpairing
:id: RUL-own_tables_given_stay
:status: ruled
:verify: required
:tags: data_own
:aliases: XP-40

At the unpairing, which tables this phone gave the X1 stays: only the phone can tell them.
:::

### Battery logs loaded back

```{needtable}
:tags: data_load
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Battery logs are loaded back from the ⋮ menu
:id: RUL-load_from_menu
:status: ruled
:verify: device
:tags: data_load
:aliases: XP-41

**Battery logs loaded back**: for a new phone, or the app installed again. ⋮ menu, *Load battery logs*.
:::

:::{rul} The file's last column is each line as the X1 wrote it
:id: RUL-load_last_column
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

The file's last column is each line as the X1 wrote it, with its CRC-8.
:::

:::{rul} The file has the date each X1's cycles count from
:id: RUL-load_cycles_date_in_file
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

The file has the date each X1's cycles count from.
:::

:::{rul} The file ends with the number of lines and a CRC-32
:id: RUL-load_file_sums
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

After the lines and the dates the cycles count from, the file has at its end the number of the log's lines and a CRC-32
over the dates and over each line as the X1 wrote it, with its address, log id and position; not over the plain values,
nor the rows that mark a gap.
:::

:::{rul} Everything worked out comes from the logs alone
:id: RUL-load_facts_from_log_alone
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

**Everything worked out comes from the logs**: the table, the drain and its history, the health, the charge lost while
off depend on the log's lines alone, not on when a sync brought them.
:::

:::{con} The same logs give the same on any phone
:id: CON-load_same_logs_same_facts
:status: ruled
:tags: data_load
:aliases: XP-41
:follows_from: RUL-load_facts_from_log_alone

The same logs give the same on any phone.
:::

:::{rul} All of the file is checked first
:id: RUL-load_all_checked_first
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

At a load, all of the file is checked first.
:::

:::{rul} One fault refuses the file
:id: RUL-load_one_fault_refuses
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

One fault refuses the file and changes nothing. A change in the plain values or in a gap's row, which are not loaded, may
go unnoticed ({need}`RUL-load_file_sums`).
:::

:::{rul} A preview shows what the file holds
:id: RUL-load_preview
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

Once the file is checked, a preview: each X1 by its address, its lines and dates, how many are new here.
:::

:::{rul} The preview offers Load or Cancel
:id: RUL-load_or_cancel
:status: ruled
:verify: device
:tags: data_load
:aliases: XP-41

The preview offers *Load* or *Cancel*.
:::

:::{rul} Lines loaded are added to their own X1
:id: RUL-load_lines_to_own_x1
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

The lines loaded are added to their own X1.
:::

:::{rul} Each line loaded is added once
:id: RUL-load_each_line_once
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

Each line loaded is added once.
:::

:::{rul} A load deletes no line
:id: RUL-load_deletes_none
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

A load deletes no line.
:::

:::{rul} After a load the logs are in order of time
:id: RUL-load_logs_in_order_of_time
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

After a load, an X1's logs are in order of time.
:::

:::{rul} After a load everything is worked out again
:id: RUL-load_worked_out_again
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

Once the lines are added, everything is worked out again.
:::

:::{con} Loading a file twice changes nothing
:id: CON-load_twice_changes_nothing
:status: ruled
:tags: data_load
:aliases: XP-41
:follows_from: RUL-load_each_line_once, RUL-load_earlier_cycles_date, RUL-load_facts_from_log_alone

Loading a file twice changes nothing.
:::

:::{rul} Of two dates for the cycles the earlier stays
:id: RUL-load_earlier_cycles_date
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

At a load, of two dates for the cycles the earlier stays.
:::

:::{rul} What is not in the file
:id: RUL-load_not_in_file
:status: ruled
:verify: required
:tags: data_load
:aliases: XP-41

**Not in the file**: the pairing, the sync log, the list of charges, the nag and the morning start.
:::

### The X1's Bluetooth service

```{needtable}
:tags: link_service
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The X1 advertises as connectable
:id: RUL-svc_advertising_connectable
:status: ruled
:verify: device
:tags: link_service
:aliases: XP-23

The X1's advertising is connectable.
:::

:::{rul} The X1's advertising goes out every 100 ms
:id: RUL-svc_advertising_interval
:status: ruled
:verify: device
:tags: link_service
:aliases: XP-23

The X1's advertising goes out every 100 ms ({need}`RUL-x1_advertises_every_100_ms`).
:::

:::{rul} The advertising carries the service's 128-bit UUID
:id: RUL-svc_advertising_uuid
:status: ruled
:verify: device
:tags: link_service
:aliases: XP-23

The advertising carries the service's 128-bit UUID — what Android's companion service matches.
:::

:::{rul} The advertising's scan response carries the name X1
:id: RUL-svc_advertising_name
:status: ruled
:verify: device
:tags: link_service
:aliases: XP-23

The advertising's scan response carries the name `X1`.
:::

:::{rul} One service, two characteristics
:id: RUL-svc_two_characteristics
:status: ruled
:verify: device
:tags: link_service
:aliases: XP-24

The X1 has one service with two characteristics, `push` and `result`.
:::

:::{rul} Both characteristics only over an encrypted, PIN-paired link
:id: RUL-svc_encrypted_only
:status: ruled
:verify: device
:tags: link_service
:aliases: XP-24

Both characteristics are used only over an encrypted, PIN-paired link.
:::

:::{rul} The characteristic push is written by the phone
:id: RUL-svc_push_written_by_phone
:status: ruled
:verify: device
:tags: link_service
:aliases: XP-24

`push` is written by the phone.
:::

:::{rul} The characteristic result is notified by the X1
:id: RUL-svc_result_notified_by_x1
:status: ruled
:verify: device
:tags: link_service
:aliases: XP-24

`result` is notified by the X1.
:::

:::{rul} Neither characteristic can be read
:id: RUL-svc_nothing_read
:status: ruled
:verify: device
:tags: link_service
:aliases: XP-24

Nothing can be read ({need}`RUL-service_not_readable`).
:::

### The pairing over Bluetooth

```{needtable}
:tags: link_pairing
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} Pairing is by LE Secure Connections
:id: RUL-pair_le_secure
:status: ruled
:verify: device
:tags: link_pairing
:aliases: XP-25

Pairing is by LE Secure Connections.
:::

:::{rul} The PIN is the pairing's passkey
:id: RUL-pair_pin_as_passkey
:status: ruled
:verify: device
:tags: link_pairing
:aliases: XP-25

The PIN ({need}`RUL-pin_file`) is the pairing's passkey.
:::

:::{rul} The X1 keeps one bond
:id: RUL-pair_one_bond
:status: ruled
:verify: device
:tags: link_pairing
:aliases: XP-25

The X1 keeps one bond: a phone paired with the PIN replaces the one before.
:::

:::{rul} The bond before is replaced only once a pairing has succeeded
:id: RUL-pair_replaced_on_success_only
:status: ruled
:verify: device
:tags: link_pairing
:aliases: XP-25

A phone replaces the one before once its pairing has succeeded, never at the asking, so a pairing tried without the PIN
leaves the bond as it was.
:::

:::{rul} A pairing asked without LE Secure Connections is hung up on
:id: RUL-pair_not_secure_hung_up
:status: ruled
:verify: device
:tags: link_pairing
:aliases: XP-25

A pairing asked without LE Secure Connections is hung up on.
:::

:::{rul} A device with nothing to type the PIN on is hung up on
:id: RUL-pair_no_typing_hung_up
:status: ruled
:verify: device
:tags: link_pairing
:aliases: XP-25

A pairing asked by a device with nothing to type the PIN on (which would pair without one) is hung up on.
:::

### The messages of a push

```{needtable}
:tags: link_messages
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The messages are little-endian
:id: RUL-msg_little_endian
:status: ruled
:verify: required
:tags: link_messages
:aliases: XP-26

The messages are little-endian, but for the battery log's lines in `85` ({need}`RUL-log_line_8_bytes`), each most
significant byte first.
:::

:::{rul} Each message goes in one write or notification
:id: RUL-msg_one_write_each
:status: ruled
:verify: device
:tags: link_messages
:aliases: XP-26

Each message goes in one write or notification.
:::

:::{rul} An MTU of 247 is asked
:id: RUL-msg_mtu_247_asked
:status: ruled
:verify: device
:tags: link_messages
:aliases: XP-26

For the messages an MTU of 247 is asked.
:::

:::{rul} With an MTU under 160 the sync is not begun
:id: RUL-msg_mtu_least_160
:status: ruled
:verify: required
:tags: link_messages

With an MTU granted under 160 the sync is not begun, and fails saying so: the longest message the app sends, the
charging curve's 157 bytes ({need}`RUL-msg_06_curve`), must go in one write ({need}`RUL-msg_one_write_each`).
:::

:::{rul} An answer shorter than its kind's fixed part fails the sync
:id: RUL-msg_short_answer_fails
:status: ruled
:verify: required
:tags: link_messages

A message from the X1 that is empty, or shorter than the fixed part of its kind, ends the sync as failed, and the sync
log says which kind came in how many bytes. The fixed parts: `81` 36 bytes, `82` 3, `86` and `87` 4. The battery log's
`85` is not judged so: a damaged one is answered with a receipt ({need}`RUL-msg_05_log_receipt`).
:::

:::{rul} Version 4 of the protocol, and no other, is spoken
:id: RUL-msg_version_4_only
:status: ruled
:verify: required
:tags: link_messages
:aliases: XP-26, XP-30

**Version 4 of the protocol; no other is spoken**.
:::

### The messages written by the phone

```{needtable}
:tags: link_from_phone
:columns: id;title
:style: table
:sort: lineno
```

The phone writes these to `push`.

:::{rul} The header, 01, begins with the protocol's version
:id: RUL-msg_01_version
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

`01` is the **header**; it begins with the protocol's version.
:::

:::{rul} The header carries the UTC time as it is sent
:id: RUL-msg_01_utc
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

After the version the header carries UTC, seconds (uint32) and milliseconds (uint16), taken as it is sent.
:::

:::{rul} The header carries the place, or that there is none
:id: RUL-msg_01_place
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

After the time the header carries whether a place follows (uint8), latitude and longitude in tenths of a degree
(two int16).
:::

:::{rul} The header lists the files held
:id: RUL-msg_01_files
:status: ruled
:verify: device
:tags: link_from_phone
:aliases: XP-26

After the place the header carries the number of files held that have not run out (uint8) and for each its kind (uint8:
0 GPS + GLONASS, 1 Galileo, 2 BDS), its first hour (in GPS hours), its size and its CRC-32 (three uint32).
:::

:::{rul} The header carries the morning start, 7 bytes
:id: RUL-msg_01_morning_start
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

After the files the header carries the **morning start** ({need}`RUL-app_morning_checkbox`), 7 bytes: flags (bit 0:
on), the start minute of the local day (uint16), the phone's UTC offset in minutes when sending (int16), the local date
of the last start in days since 2000-01-01 (uint16).
:::

:::{rul} A morning start that is off is seven zero bytes
:id: RUL-msg_01_morning_start_off
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

In the header, a morning start that is off is seven zero bytes.
:::

:::{rul} The header carries the zone's next clock change, 6 bytes
:id: RUL-msg_01_clock_change
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

After the morning start the header carries the zone's next clock change, 6 bytes: its UTC time (uint32, 0: none known)
and the UTC offset in minutes after it (int16); six zero bytes when the morning start is off.
:::

:::{rul} The header's leave, bit 0: noise allowed
:id: RUL-msg_01_leave_noise
:status: ruled
:verify: device
:tags: link_from_phone
:aliases: XP-26

After the clock change the header carries the **leave**, one byte, whose bit 0 is noise allowed — the phone not in Do
Not Disturb (`getCurrentInterruptionFilter()` is `INTERRUPTION_FILTER_ALL`).
:::

:::{rul} The header's leave, bit 1: the nag's checkbox unticked
:id: RUL-msg_01_leave_nag_off
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

Bit 1 of the header's leave is the nag's checkbox unticked ({need}`RUL-app_nag_checkbox`).
:::

:::{rul} The header says what the app holds of the battery log
:id: RUL-msg_01_log_held
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

After the leave the header carries what the app holds of the battery log: its id (uint16) and the next position it lacks
(uint32); zeros for none.
:::

:::{rul} 02 is a piece of a file
:id: RUL-msg_02_data
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

`02` is **data**: which file (uint8), the offset (uint32), up to MTU − 9 bytes (238 at MTU 247; a write carries MTU − 3).
:::

:::{rul} 03 is the end
:id: RUL-msg_03_end
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

`03` is the **end**.
:::

:::{rul} 04 is the battery table
:id: RUL-msg_04_table
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

`04` is the **table**: flags (bit 0: after a full run, to be kept at once; bit 1: every step measured), the drain in
hundredths of a percent an hour (uint16), the first step in millivolts (uint16), the number of steps (uint8), a percent
for each (uint8), CRC-16. About 115 bytes.
:::

:::{rul} The table is sent when the CRC-16 told differs from the app's
:id: RUL-msg_04_when_sent
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

The table is sent when the CRC-16 told differs from the app's ({need}`RUL-app_table_leaves_others`), so an X1 that lost
its table has it again at its next push.
:::

:::{rul} 05 is the receipt for the battery log
:id: RUL-msg_05_log_receipt
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

`05` is the **receipt for the log**: its id (uint16) and the next position it lacks (uint32), everything before it
checked and **stored**, with a CRC-16.
:::

:::{rul} 06 is the charging curve
:id: RUL-msg_06_curve
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

`06` is the **charging curve** ({need}`RUL-log_curve_worked_out`): flags (0), then 51 points, every 2 % from 0 to
100 % — the seconds of charging from empty (uint16) and the cable's voltage in 10 mV steps from 3.30 V (uint8, 255 not
known) — and a CRC-16: 157 bytes.
:::

:::{rul} The curve is sent when the CRC-16 told differs from the app's
:id: RUL-msg_06_when_sent
:status: ruled
:verify: required
:tags: link_from_phone
:aliases: XP-26

The charging curve is sent when the CRC-16 told differs from the app's ({need}`RUL-log_curve_only_with_own_table`,
{need}`RUL-log_curve_below_table_not_sent`, {need}`RUL-log_curve_bad_seconds_not_sent`).
:::

### The X1's answer to the header

```{needtable}
:tags: link_answer
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} 81 is the answer to the header, 39 bytes
:id: RUL-msg_81_answer
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

`81`, notified on `result` by the X1, is the answer to the header, 39 bytes.
:::

:::{rul} 81 begins with the files the X1 wants
:id: RUL-msg_81_files_wanted
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

`81` begins with the files the X1 wants (a bit for each kind).
:::

:::{rul} 81 says whether the morning start opened the window
:id: RUL-msg_81_window_flags
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the files wanted `81` carries flags (bit 0: this window was opened by the morning start).
:::

:::{rul} 81 then carries the battery, 6 bytes
:id: RUL-msg_81_battery
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After its flags `81` carries the **battery**, 6 bytes: the millivolts, the percent, the battery's flags and the drain.
:::

:::{rul} The battery's millivolts in 81
:id: RUL-msg_81_battery_millivolts
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

The battery in `81` begins with its millivolts (uint16).
:::

:::{rul} The battery's percent in 81
:id: RUL-msg_81_battery_percent
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the millivolts comes the percent (uint8; on the cable counted by time, `firmware.md`
{need}`RUL-charge_on_the_cable`).
:::

:::{rul} The battery's flags in 81
:id: RUL-msg_81_battery_flags
:status: ruled
:verify: device
:tags: link_answer
:aliases: XP-26

After the percent come the battery's flags: bit 0 plugged in, bit 1 charging, bit 2 the percent is no estimate, bit 3
the table in use has every step measured, bit 4 the logger on, bit 5 full — on the cable, the charger idle, above 4.25 V.
:::

:::{rul} The drain while logging in 81
:id: RUL-msg_81_battery_drain
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the battery's flags comes the drain while logging in hundredths of a percent an hour (uint16,
{need}`RUL-drain_from_the_app`).
:::

:::{rul} 81 then carries the charge, 17 bytes
:id: RUL-msg_81_charge
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the battery `81` carries the **charge**, 17 bytes, from the window's cause to the charge read at the last
switch-on.
:::

:::{rul} The window's cause in 81
:id: RUL-msg_81_charge_cause
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

The charge in `81` begins with the window's cause (uint8: 0 a switch-on or double click, 1 the morning start, 2 the
cable in, 3 the cable out, 4 the charge at 80 %, 5 an ask past 80 %, 6 the switch-off, 7 full).
:::

:::{rul} The charge before the plug in 81
:id: RUL-msg_81_charge_before_plug
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the cause comes the charge before the plug (uint8, 255 none).
:::

:::{rul} The charge's flags in 81
:id: RUL-msg_81_charge_flags
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the charge before the plug come the charge's flags: bit 0 that charge an estimate, bit 1 the charging curve in use
is the app's, bit 2 the last charge's end an estimate, bit 3 nagging aloud now, bit 4 the nag off for this charge, bit 5
the last charge counted in the cycles.
:::

:::{rul} The minutes on the cable in 81
:id: RUL-msg_81_charge_minutes
:status: ruled
:verify: device
:tags: link_answer
:aliases: XP-26

After the charge's flags come the minutes on the cable (uint16: of this charge while plugged, of the last one after).
:::

:::{rul} The charging rate in 81
:id: RUL-msg_81_charge_rate
:status: ruled
:verify: device
:tags: link_answer
:aliases: XP-26

After the minutes on the cable comes the charging rate in seconds a percent (uint16: the curve's from empty to 80 %, over
80).
:::

:::{rul} The cycles in 81
:id: RUL-msg_81_charge_cycles
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the charging rate come the cycles in hundredths (uint32).
:::

:::{rul} The last charge's end in 81
:id: RUL-msg_81_last_charge_end
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the cycles comes the last charge, first its end (uint8, 255 none; `firmware.md` {need}`RUL-last_charge_every_push`).
:::

:::{rul} The last charge's minutes past 80 % in 81
:id: RUL-msg_81_last_charge_past_80
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the last charge's end come its minutes past 80 % (uint16, 0 with no last charge told, as while plugged in).
:::

:::{rul} The minutes since the last charge's unplugging in 81
:id: RUL-msg_81_since_unplugging
:status: ruled
:verify: device
:tags: link_answer
:aliases: XP-26

After the last charge's minutes past 80 % come the minutes since its unplugging (uint16, 65535 with no last charge told,
as while plugged in, or one from before this start of the controller).
:::

:::{rul} The charge read at the last switch-on in 81
:id: RUL-msg_81_charge_at_switch_on
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

The charge in `81` ends with the charge read at the last switch-on before the receiver started (uint8, 255 none;
`firmware.md` {need}`RUL-switch_on_charge_at_rest`).
:::

:::{rul} 81 tells the table in use by its CRC-16
:id: RUL-msg_81_table_crc
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the charge `81` carries the CRC-16 of the table in use (uint16, 0: the X1's own).
:::

:::{rul} 81 tells the battery log's id and where it will be sent from
:id: RUL-msg_81_log_position
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the table's CRC-16 `81` carries the battery log's id (uint16) and the position it will be sent from (uint32), so
that a first message lost is missed.
:::

:::{rul} 81 tells the charging curve in use by its CRC-16
:id: RUL-msg_81_curve_crc
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

After the battery log's position `81` carries the CRC-16 of the charging curve in use (uint16, 0: the X1's own).
:::

:::{rul} 81 ends with the firmware's version
:id: RUL-msg_81_firmware_version
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

`81` ends with the **firmware's version**, 3 bytes.
:::

:::{rul} The app shows the firmware's version in the X1's card
:id: RUL-msg_firmware_version_shown
:status: ruled
:verify: device
:tags: link_answer
:aliases: XP-26

The app shows the firmware's version in the X1's card.
:::

:::{rul} The app does not compare the firmware's version
:id: RUL-msg_firmware_not_compared
:status: ruled
:verify: required
:tags: link_answer
:aliases: XP-26

The app compares nothing of the firmware's version; only the protocol has to match.
:::

### The X1's other messages

```{needtable}
:tags: link_from_x1
:columns: id;title
:style: table
:sort: lineno
```

The X1 notifies these too on `result`.

:::{rul} 82 is a file's result
:id: RUL-msg_82_file_result
:status: ruled
:verify: required
:tags: link_from_x1
:aliases: XP-26, XP-30

`82` is a file's **result**: which, and 0 taken, 1 checksum wrong, 2 too big, 3 incomplete.
:::

:::{rul} 83 is done
:id: RUL-msg_83_done
:status: ruled
:verify: required
:tags: link_from_x1
:aliases: XP-26

`83` is **done**.
:::

:::{rul} Another version of the protocol is refused with 84
:id: RUL-msg_84_other_version
:status: ruled
:verify: device
:tags: link_from_x1
:aliases: XP-26, XP-30

The X1 answers another version of the protocol at once with `84`, **refused**, and hangs up.
:::

:::{rul} A header that does not pass its checks is refused with 84
:id: RUL-msg_84_bad_header
:status: ruled
:verify: device
:tags: link_from_x1
:aliases: XP-26, XP-30

A header that does not pass its checks is refused at once, with `84`.
:::

:::{rul} A fourth push in one window is refused with 84
:id: RUL-msg_84_fourth_push
:status: ruled
:verify: device
:tags: link_from_x1
:aliases: XP-26

A fourth push in one window is refused with `84`.
:::

:::{rul} 84 tells the protocol's version the X1 speaks and its firmware's
:id: RUL-msg_84_versions_told
:status: ruled
:verify: required
:tags: link_from_x1
:aliases: XP-26

`84` carries the protocol's version the X1 speaks (uint8) and its firmware's, 3 bytes.
:::

:::{rul} Refused for another version of the protocol, the app says which of the two to update
:id: RUL-msg_84_which_to_update
:status: ruled
:verify: required
:tags: link_from_x1
:aliases: XP-26

At an `84` with another version of the protocol, the app says which of the two, the X1 or the app, to update.
:::

:::{rul} Refused with the same protocol, the app says to try again
:id: RUL-msg_84_try_again
:status: ruled
:verify: required
:tags: link_from_x1
:aliases: XP-26

At an `84` with the same protocol, the app says to try again.
:::

:::{rul} The X1 sends the battery log on its own, after the phone's end
:id: RUL-msg_85_when_sent
:status: ruled
:verify: device
:tags: link_from_x1
:aliases: XP-26

`85`, the **battery log**, is sent by the X1 on its own after the phone's end, before done.
:::

:::{rul} 85 carries up to 29 lines of the battery log
:id: RUL-msg_85_log
:status: ruled
:verify: required
:tags: link_from_x1
:aliases: XP-26

`85` carries the log's id (uint16), the first line's position (uint32), the number of lines with the last message marked
(uint8), up to 29 lines, each with its own CRC-8, and a CRC-16 over the whole message — 242 bytes.
:::

:::{rul} No message asks for the battery log
:id: RUL-msg_85_never_asked
:status: ruled
:verify: none
:omit_reason: Says what does not exist: no message to test (a push writes only the header, table, curve and end: PushTest.kt:86)
:tags: link_from_x1
:aliases: XP-26

There is no message by which the phone asks for the battery log.
:::

:::{rul} 86 is the receipt for the table
:id: RUL-msg_86_table_receipt
:status: ruled
:verify: required
:tags: link_from_x1
:aliases: XP-26

`86` is the **receipt for the table**: taken, or refused as damaged, and the CRC-16 of the table now in use.
:::

:::{rul} A table refused or without a receipt is sent once more
:id: RUL-msg_86_sent_again
:status: ruled
:verify: required
:tags: link_from_x1
:aliases: XP-26

No receipt or a refusal: the table is sent once more in the same push, then at the next.
:::

:::{rul} 87 is the receipt for the curve
:id: RUL-msg_87_curve_receipt
:status: ruled
:verify: required
:tags: link_from_x1
:aliases: XP-26

`87` is the **receipt for the curve**, as `86` for the table.
:::

### The files of a push

```{needtable}
:tags: link_files
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The phone computes each file's CRC-32
:id: RUL-xfer_crc_by_phone
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-27

Each file's CRC-32 is computed by the phone.
:::

:::{rul} At the header the X1 gives the receiver the time
:id: RUL-xfer_receiver_given_time
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

At the header, with the logger on, the X1 gives the receiver the time (`$PAIR590`), counted on from the header's arrival.
:::

:::{rul} After the time the X1 gives the receiver the position
:id: RUL-xfer_receiver_given_position
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

After the time the X1 gives the receiver the position, when the header has one (`$PAIR600`, its bearing an integer: `0.0`
is refused with result 4).
:::

:::{rul} After the position the X1 gives the receiver the 6-hour orbits
:id: RUL-xfer_receiver_given_orbits
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

After the position, or after the time when the header has no position, the X1 gives the receiver the 6-hour orbits of the
set it holds (Host EPO).
:::

:::{rul} The X1 answers which files it wants
:id: RUL-xfer_wants_lacking_or_older
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

The X1 answers the header on `result` with which files it wants: those it lacks or holds older, or with the same first
hour and another CRC-32 ({need}`RUL-xfer_newer_by_first_hour`).
:::

:::{rul} Newer goes by the first hour, the same by the CRC-32
:id: RUL-xfer_newer_by_first_hour
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

A file is newer by the first hour, the same by the CRC-32 ({need}`RUL-missing_or_older_sent`).
:::

:::{rul} A file wanted goes into the free slot
:id: RUL-xfer_into_free_slot
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

A file wanted goes into the free slot (`firmware.md` {need}`RUL-push_writes_unused_slot`).
:::

:::{rul} The files not wanted are copied over from the slot in use
:id: RUL-xfer_not_wanted_copied
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

The files not wanted are copied over into the free slot from the slot in use, so that a slot always holds a whole set.
:::

:::{rul} GPS + GLONASS goes first
:id: RUL-xfer_gps_glonass_first
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

Of the files wanted, GPS + GLONASS goes first.
:::

:::{rul} Each file is received into RAM and its CRC-32 checked there
:id: RUL-xfer_checked_in_ram
:status: ruled
:verify: device
:tags: link_files
:aliases: XP-28

Each file is received into RAM, its CRC-32 checked there ({need}`RUL-xfer_no_ram_straight_to_flash`).
:::

:::{rul} With RAM, only a whole, right file is written to the flash
:id: RUL-xfer_only_right_file_written
:status: ruled
:verify: device
:tags: link_files
:aliases: XP-28

Received into RAM, only a whole, right file is written to the flash.
:::

:::{rul} The phone waits for a file's result before sending the next
:id: RUL-xfer_phone_waits_for_result
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

A file written, its result goes to the phone, which waits for it before sending the next file.
:::

:::{rul} With no RAM to be had, the file goes straight to the flash
:id: RUL-xfer_no_ram_straight_to_flash
:status: ruled
:verify: device
:tags: link_files
:aliases: XP-28

No RAM to be had: the file goes straight to the flash as it comes, into the slot not in use, which counts only once every file
in it is whole and right (`firmware.md` {need}`RUL-slot_used_when_whole`).
:::

:::{rul} A newer set stored while the orbits go out is given from its first system
:id: RUL-xfer_newer_set_meanwhile
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-28

A newer set stored while the 6-hour orbits go out: that set's hour is given from its first system on.
:::

:::{rul} Nothing is erased in advance
:id: RUL-nothing_erased_in_advance
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-29

Nothing is erased in advance: the controller's flash path, which Bluetooth's bond store uses too,
erases each page as it writes it.
:::

:::{con} What writing a whole set costs in a push
:id: CON-set_write_time
:status: ruled
:tags: link_files
:follows_from: RUL-nothing_erased_in_advance

A whole set written in a push costs ~4 s.
:::

:::{rul} The X1 tells a result for each file wanted
:id: RUL-xfer_result_for_each_file
:status: ruled
:verify: device
:tags: link_files
:aliases: XP-30

The X1 tells on `result` a result ({need}`RUL-msg_82_file_result`) for each file wanted — as each comes in, at once for
one that comes out of order or loses a message, or at the end for one that did not come in.
:::

:::{rul} After the results comes done
:id: RUL-xfer_done_after_results
:status: ruled
:verify: device
:tags: link_files
:aliases: XP-30

After the files' results comes done ({need}`RUL-msg_85_when_sent`, {need}`RUL-app_log_done_when_confirmed`).
:::

:::{rul} After done the X1 hangs up
:id: RUL-xfer_hangs_up_after_done
:status: ruled
:verify: device
:tags: link_files
:aliases: XP-30

After done the X1 hangs up.
:::

:::{rul} After hanging up the X1 switches Bluetooth off
:id: RUL-xfer_bluetooth_off_after_done
:status: ruled
:verify: device
:tags: link_files
:aliases: XP-30

Having hung up after done, the X1 switches Bluetooth off.
:::

:::{rul} A set is taken whole or not at all
:id: RUL-xfer_set_whole_or_not
:status: ruled
:verify: required
:tags: link_files
:aliases: XP-30

A set is taken whole or not at all.
:::

:::{rul} When the set is not taken, a "taken" already given is taken back
:id: RUL-xfer_taken_taken_back
:status: ruled
:verify: device
:tags: link_files
:aliases: XP-30

When a set is not taken — another file wrong, or the X1's flash failing — a "taken" already given is taken back by
"incomplete" before done.
:::

:::{rul} A flash failure before the X1's answer is told as "incomplete"
:id: RUL-xfer_early_flash_failure_told
:status: ruled
:verify: device
:tags: link_files
:aliases: XP-30

A flash failure while the files not wanted are copied over ({need}`RUL-xfer_not_wanted_copied`) is told the same way, by
"incomplete" for each file wanted, before the answer to the header, which then wants none.
:::

### The charging curve from the log

```{needtable}
:tags: data_curve
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} The charging curve is worked out with the battery table
:id: RUL-log_curve_worked_out
:status: ruled
:verify: required
:tags: data_curve
:aliases: XP-42

**The charging curve, worked out with the battery table**: from the same log, at the same moments.
:::

:::{rul} The curve is worked out again whenever the table changes
:id: RUL-log_curve_again_with_table
:status: ruled
:verify: required
:tags: data_curve
:aliases: XP-42

The curve is worked out again whenever the table changes — the curve's percent is the table's.
:::

:::{rul} One curve, from empty to the charger's "done"
:id: RUL-log_curve_empty_to_done
:status: ruled
:verify: required
:tags: data_curve
:aliases: XP-42

There is one curve, from empty to the charger's "done" along the seconds of charging.
:::

:::{rul} The curve has a point every 2 %
:id: RUL-log_curve_point_every_2
:status: ruled
:verify: required
:tags: data_curve
:aliases: XP-42

The curve has a point every 2 % (`firmware.md` {need}`RUL-curve_51_points`).
:::

:::{rul} The seed is a new X1's curve, the same as the firmware's own
:id: RUL-log_curve_seed
:status: ruled
:verify: required
:tags: data_curve
:aliases: XP-42

**The seed**: a new X1's curve, metered, the same as the firmware's own (`firmware.md` {need}`RUL-curve_of_a_new_x1`).
:::

### The charges that teach the curve

```{needtable}
:tags: data_curve_charge
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A charge teaches only with the logger off throughout
:id: RUL-log_curve_logger_off
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

**A charge that teaches** has the logger off throughout.
:::

:::{rul} A charge starts at the last reading off the cable before the plug
:id: RUL-log_curve_charge_start
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

A charge's start is the last reading off the cable before the plug, by the table.
:::

:::{rul} A charge ends at the next switch-on's reading, else a minute after the unplugging
:id: RUL-log_curve_charge_end
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

A charge's end is the first reading at the next switch-on, unless that comes within a minute of the unplugging, else the
one a minute after the unplugging (10–20 mV high), by the table.
:::

:::{rul} Where the charger said done, the charge's end is 100 %
:id: RUL-log_curve_charge_end_done
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

Where the charger said done, the charge's end is 100 %, the time after that not counted.
:::

:::{rul} A charge teaches only if it gained 5 % or more
:id: RUL-log_curve_least_gain
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

A charge that teaches gained 5 % or more.
:::

:::{rul} Done is the charger idle above 4.25 V after it was busy
:id: RUL-log_curve_done_mark
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

Done is the charger idle above 4.25 V after it was busy.
:::

:::{rul} The charger idle below 4.25 V is a pause
:id: RUL-log_curve_idle_is_pause
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

The charger idle below 4.25 V is a pause, its time not counted.
:::

:::{rul} What cuts a charge
:id: RUL-log_curve_charge_cut
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

A gap, an unreadable line, a restart on the cable or the step from loaded lines to the X1's own cuts a charge.
:::

:::{rul} A reading less than a minute after an unplugging starts no charge
:id: RUL-log_curve_early_reading
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

A reading less than a minute after an unplugging starts no charge.
:::

:::{rul} Only voltages with the charger busy are used
:id: RUL-log_curve_busy_voltages
:status: ruled
:verify: required
:tags: data_curve_charge
:aliases: XP-42

Only voltages with the charger busy are used.
:::

### The curve's stretches

```{needtable}
:tags: data_curve_stretch
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} A charge's stretch is its busy seconds over the curve's
:id: RUL-log_curve_stretch_of_charge
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

A charge is laid on the curve as it stood: its busy seconds over the curve's seconds between its two ends is its stretch.
:::

:::{rul} Every 2 % stretch passed gets the curve's seconds times the charge's stretch
:id: RUL-log_curve_passed_stretch
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

Every 2 % stretch a charge passed, wholly or in part, gets the curve's seconds there times the charge's stretch — a trip
gives a stretch's length, not the shape inside it.
:::

:::{rul} A charge's voltages give each point passed its voltage
:id: RUL-log_curve_voltages_laid
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

A charge's voltages, from 120 s after the plug, are laid the same way and give each point passed from the first of them on
its voltage.
:::

:::{rul} The charges are taken oldest first, from the seed
:id: RUL-log_curve_oldest_first
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

The charges are taken oldest first, from the seed.
:::

:::{rul} Each stretch is the average of the newest 10 charges through it
:id: RUL-log_curve_average_of_10
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

**Each stretch** is the average of the newest 10 charges through it, none older than 90 days before the newest charge that
teaches, through that stretch or not.
:::

:::{rul} With no charge within the 90 days, the latest one alone counts
:id: RUL-log_curve_latest_alone
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

With no charge through a stretch within the 90 days, it is the latest one alone, however old.
:::

:::{con} One trip updates a stretch rarely passed
:id: CON-one_trip_updates_stretch
:status: ruled
:tags: data_curve_stretch
:follows_from: RUL-log_curve_latest_alone

With no charge through a stretch within 90 days the latest one alone counts, so one trip through a stretch rarely passed updates it.
:::

:::{rul} A stretch never passed below 76 % is the seed's, scaled
:id: RUL-log_curve_never_passed_scaled
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

**A stretch never passed** below 76 % is the seed's, scaled as the passed ones there together differ from theirs.
:::

:::{rul} A stretch never passed from 76 % up is the seed's own time, not scaled
:id: RUL-log_curve_never_passed_top
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

**A stretch never passed** from 76 % up, where the voltage is flat and the current falls, is the seed's own time, not
scaled. With age the cell holds less, which shortens every stretch, and its resistance grows, which lengthens the end:
scaled by the middle the end would be changed the wrong way.
:::

The seed's time is the nearer, not a safe one. One full charge measures it.

:::{con} On an aged cell never charged full the percent runs ahead
:id: CON-aged_cell_percent_runs_ahead
:status: ruled
:tags: data_curve_stretch
:follows_from: RUL-log_curve_never_passed_top

On an aged cell never charged full the seed's time above 76 % is still short, so the percent runs ahead near the top and waits at 99 %
for the charger's "done".
:::

:::{con} None of this touches the charge read unplugged
:id: CON-log_curve_unplugged_untouched
:status: ruled
:tags: data_curve_stretch
:aliases: XP-42
:follows_from: RUL-charge_read_from_voltage

Unplugged, the charge is read from the voltage, and nothing of the charging curve touches it (`firmware.md`
{need}`RUL-charge_until_first_reading`).
:::

:::{rul} A voltage no charge gave is the seed's
:id: RUL-log_curve_voltage_of_seed
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

A voltage no charge gave is the seed's.
:::

:::{rul} The voltage never falls along the curve
:id: RUL-log_curve_never_falls
:status: ruled
:verify: required
:tags: data_curve_stretch
:aliases: XP-42

The voltage never falls along the curve: a run of points that falls takes its average — the cable's voltage creeps up for
minutes after a plug, so a charge begun at a point reads lower just above it than one passing through.
:::

### The curve sent and shown

```{needtable}
:tags: data_curve_sent
:columns: id;title
:style: table
:sort: lineno
```

:::{rul} At every point the curve's voltage is above the battery table's
:id: RUL-log_curve_above_table
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

**Above the battery table**: at every point of the curve ({need}`RUL-log_curve_point_every_2`) whose voltage is known, it
is above the table's voltage for that percent.
:::

:::{rul} A curve not above the table is not sent
:id: RUL-log_curve_below_table_not_sent
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

A curve that fails to be above the battery table ({need}`RUL-log_curve_above_table`) is not sent.
:::

:::{rul} A curve whose seconds do not rise or pass 65535 is not sent
:id: RUL-log_curve_bad_seconds_not_sent
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

A curve whose seconds do not rise or pass 65535 is not sent.
:::

:::{con} When a curve is not sent, the one sent last stays
:id: CON-log_curve_last_sent_stays
:status: ruled
:tags: data_curve_sent
:aliases: XP-42
:follows_from: RUL-log_curve_below_table_not_sent, RUL-log_curve_bad_seconds_not_sent, RUL-curve_kept_in_flash

When a curve is not sent for failing its checks, the one sent last stays.
:::

:::{rul} The curve is sent after the table, in the same push
:id: RUL-log_curve_sent_after_table
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

The curve is **sent** after the table, in the same push.
:::

:::{rul} The curve goes only to an X1 that uses the app's own table
:id: RUL-log_curve_only_with_own_table
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

The curve is sent only to an X1 that uses the app's own table: its percents are that table's.
:::

:::{rul} The seed is sent too
:id: RUL-log_curve_seed_sent
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

The seed is sent too.
:::

:::{rul} With no table there is no curve
:id: RUL-log_curve_none_without_table
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

With no table there is no curve.
:::

:::{rul} The battery card shows the time from empty to full
:id: RUL-log_curve_shown_time
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

The battery card shows the time from empty to full by the curve.
:::

:::{rul} The battery card shows how far the curve lies above the table at 50 %
:id: RUL-log_curve_shown_above_table
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

The battery card shows how far the curve lies above the table at 50 %: read together with the hours of a full discharge,
it tells the cell's ageing.
:::

:::{rul} The curve's time is marked ~ while a stretch is the seed's
:id: RUL-log_curve_shown_estimate
:status: ruled
:verify: required
:tags: data_curve_sent
:aliases: XP-42

On the battery card, `~` before the curve's time while a stretch of the curve is the seed's; its millivolts are not marked.
:::
