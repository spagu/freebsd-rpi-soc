#!/bin/sh
# Host tests of tools/*.sh with stub commands first in PATH.
#   sh tests/test_tools.sh
# Needs POSIX sh and awk; runs no kernel command and touches no device.
# There is no gcov for sh, so the branch map below is the coverage record:
# every branch of every script names the case that exercises it.
#
# Layout: tools_harness.sh (stubs, assertions), tools_cases/*.sh (cases).
# Case names below are the case_* functions in tools_cases/.
#
# Branch map, tools/lib.sh and tools/lib-stats.sh
#   toolInit: scratch dir fails                p1_mktemp_fail
#   toolDie, requireRoot (root / not root)     every *_notroot, *_usage
#   needUint: empty, zero, text, ok            lib_need, p1_usage
#   needNumber: bad, ok                        lib_need, p1_usage_tolerance
#   isNumber, numLe/numGt/numEq, "na"          lib_numbers, p1_no_samples
#   check pass/fail, mustPass stops            lib_check_and_mustpass
#   cleanup: hooks newest first, hook fails,
#     modules newest first, unload fails       lib_hook_order_and_modules,
#                                              lib_cleanup_hook_failure,
#                                              p1_cycle_unload_fails
#   cleanup runs once (toolFinish then EXIT)   every run that finishes
#   EXIT trap: finished / aborted, rc 0 -> 1,
#     rc kept, INT, HUP, TERM                  lib_exit_paths, lib_signals,
#                                              p1_term_signal_cleans_up
#   toolFinish pass / fail exit                p1_pass, p1_rpitemp_load_fails
#   modulePath: MODDIR, driver tree, tools
#     tree (test-only modules), name           lib_modulePath
#   loadModule: ok, already loaded, kldload
#     fails; unloadModule ok / fails           lib_load_unload, lib_load_fails
#   cycleModule: ok, no hook, unload fails,
#     load fails, hook fails                   lib_cycle_ok_without_hook,
#                                              lib_cycle_failures,
#                                              lib_cycle_unload_and_hook_failures
#   toCelsius: C suffix, plain, milli,
#     negative, bad, empty                     lib_celsius
#   readCelsius / readNumber: ok, unreadable,
#     not a number                             lib_read_helpers
#   collectSamples: ok, dropped round          lib_samples_and_stats
#   statSummary, pairStats: n=0, constant
#     series (corr na), +1, -1, statField      lib_samples_and_stats,
#                                              lib_pearson_exact
#
# tools/phase0-recon.sh
#   usage, not a directory, same dir           p0_usage
#   not root                                   p0_notroot
#   out dir cannot be made                     p0_outdir_uncreatable
#   no DTB (glob matches nothing)              p0_nodtb
#   dtc ok with nodes / without nodes / fails  p0_pass, p0_no_matching_nodes,
#                                              p0_dtc_fail
#   multi-line reg, dma-ranges, pattern env    p0_pass, p0_pattern_override
#   acpidump ok / fails, devinfo ok / fails    p0_pass,
#                                              p0_acpi_devinfo_fail_and_absent
#   /dev/vcio present / absent                 p0_pass, same
#   read-only: no kld call                     p0_no_writes_outside_out
#
# tools/phase1-temp-vs-fan.sh
#   env checks                                 p1_usage, p1_usage_cycles,
#                                              p1_usage_tolerance
#   rp1fan missing                             p1_rp1fan_missing
#   OID discovery / no temp oid / overrides    p1_pass, p1_no_fan_temp_oid,
#                                              p1_oid_overrides
#   fanRunning: rpm, speed after rpm 0, speed
#     only, neither                            p1_pass, p1_fan_rpm_zero_speed_on,
#                                              p1_fan_speed_only, p1_fan_stopped
#   REQUIRE_RUNNING=0                          p1_fan_stopped_allowed
#   fan temp unreadable                        p1_fan_temp_unreadable
#   rpitemp already loaded / load fails        p1_rpitemp_already_loaded,
#                                              p1_rpitemp_load_fails
#   temperature unreadable (before / after
#     the cycles)                              p1_temperature_unreadable,
#                                              p1_temperature_lost_after_cycles
#   sample errors over limit                   p1_sample_errors
#   no samples; over tolerance; at boundary    p1_no_samples, p1_tolerance,
#                                              p1_tolerance_boundary
#   cycle: unload fails, load fails, fan
#     stops mid-cycle                          p1_cycle_unload_fails,
#                                              p1_cycle_load_fails,
#                                              p1_cycle_hook_fails
#   fan lost at the end                        p1_fan_lost_after
#
# tools/phase2-freq.sh
#   usage (flag, ITERS, MARGIN), not root      p2_usage, p2_usage_iters,
#                                              p2_usage_margin, p2_notroot
#   rpifreq / rpitemp load fails               p2_rpifreq_load_fails,
#                                              p2_rpitemp_beside_fails
#   no levels, freq unreadable                 p2_no_levels, p2_freq_unreadable
#   powerd running at start / not              p2_powerd_stopped_and_restarted,
#                                              p2_pass
#   set refused, readback differs              p2_set_refused,
#                                              p2_readback_differs
#   readback / temperature unreadable          p2_readback_unreadable,
#                                              p2_no_temperature
#   rate check: fails, skipped (1 level)       p2_slower_at_top,
#                                              p2_single_level
#   restore verified / unreadable              p2_pass, p2_restore_unreadable
#   --powerd: raises, does not, 1 or n CPUs,
#     helpers stopped                          p2_powerd_raises_clock,
#                                              p2_powerd_does_not_raise,
#                                              p2_powerd_one_cpu
#
# tools/phase3-rng.sh
#   env, root, load fails                      rng_usage, rng_usage_wait,
#                                              rng_notroot, rng_load_fails
#   listed by name / by mask / not listed      rng_pass, rng_listed_by_mask,
#                                              rng_not_listed
#   counters unreadable (each of 3)            rng_counters_unreadable,
#                                              rng_counter_resets_missing,
#                                              rng_counter_empty_missing
#   read fails, no growth, wait read fails     rng_read_fails, rng_no_growth,
#                                              rng_counter_read_fails_in_wait
#   resets changed / unreadable                rng_resets_changed,
#                                              rng_resets_unreadable_and_empty
#   unload fails, still listed, random dead    rng_unload_fails,
#                                              rng_still_listed_after_unload,
#                                              rng_random_dead_after_unload
#
# tools/phase3-wdog.sh
#   usage, env, root, load fails               wdog_usage, wdog_usage_settle,
#                                              wdog_usage_hangwait,
#                                              wdog_notroot, wdog_load_fails
#   --hang refused (no flag value / 0)         wdog_hang_refused
#   no /dev/fido, armed at load, count
#     unreadable                               wdog_no_fido,
#                                              wdog_armed_at_load,
#                                              wdog_count_unreadable
#   watchdogd fails, no pid                    wdog_watchdogd_fails,
#                                              wdog_no_pid
#   not armed, timeout too long, timeout
#     unreadable                               wdog_not_armed,
#                                              wdog_timeout_too_long,
#                                              wdog_timeout_unreadable_when_armed
#   stopDog with / without a pid; disarmed
#     / not disarmed; unload refused           wdog_pass, wdog_not_disarmed
#   --hang with owner: board survives path     wdog_hang
#   (the path where the board resets cannot run on a host)
#
# tools/phase4-temp-vs-fw.sh
#   env, root                                  p4_usage, p4_usage_cycles,
#                                              p4_usage_tolerance, p4_notroot
#   no firmware oid, load fails                p4_no_firmware_oid,
#                                              p4_load_fails
#   temperature / raw / firmware unreadable    p4_temperature_unreadable,
#                                              p4_raw_unreadable,
#                                              p4_firmware_unreadable
#   sample errors, tolerance                   p4_sample_errors, p4_tolerance
#   valid bit 16 / 10 / both / none            p4_pass_bit16, p4_pass_bit10,
#                                              p4_both_bits, p4_no_valid_bit
#   cycles fail                                p4_cycles_fail
#
# tools/lib-operator.sh (through the bench scripts)
#   relErrPct (ok, EXPECTED 0 -> na), absDiff   ck_pass, ck_counter_off,
#                                              pw_frequency_off,
#                                              pw_pwm_freq_unreadable
#   stepDone pass / fail, stepMust stops        ck_pass, ck_kenv_fails
#   planLine, planEnd                          ck_dry_run, ax_dry_run, pw_dry_run
#
# tools/lib-jumper.sh (through clk-pin.sh and pwm-check.sh)
#   jumperNeedPin: bad pin                     ck_usage, pw_usage_owner_root
#   jumperFindTool: found / missing            ck_pass, ck_no_gpiocount,
#                                              pw_no_gpiocount
#   jumperPreflight: not an input, function
#     unreadable, gpiocount -c refuses         ck_jumper_refused,
#                                              pw_jumper_refused
#   jumperMeasure / jumperField                ck_pass, pw_pass
#   jumperUseSample, jumperMeasure -s -x,
#     jumperQuality (no wire)                  ck_sample_pass, pw_sample_pass
#   jumperFreqStep: in tolerance, boundary,
#     outside, measurement failed (status,
#     no output)                               ck_pass, ck_tolerance_boundary,
#                                              ck_counter_off,
#                                              ck_measurement_fails,
#                                              pw_measurement_fails
#   jumperDutyStep: in tolerance, boundary,
#     outside, no duty keys, failed            pw_pass, pw_duty_off_and_boundary,
#                                              pw_no_duty_keys,
#                                              pw_measurement_fails
#
# tools/clk-pin.sh
#   usage, dry run, owner, root                ck_usage, ck_dry_run,
#                                              ck_needs_owner_and_root
#   jumper pin refused (exit 3)                ck_jumper_refused
#   no wire (sampling): pass, owner,
#     tolerance 0.5 %, slow sampler            ck_sample_pass,
#                                              ck_sample_needs_owner,
#                                              ck_sample_tolerance,
#                                              ck_sample_too_slow
#   low rate refused, next one tried;
#     rate overrides                           ck_low_rate_retried_for_a_slow_divider,
#                                              ck_rate_overrides
#   kenv fails / prior value restored          ck_kenv_fails,
#                                              ck_prior_kenv_restored
#   load fails                                 ck_load_fails
#   GP0 enabled at start (exit 3)              ck_refused_when_enabled
#   pin unreadable / already alt0 / write
#     refused (exit 3) / readback wrong        ck_pin_unreadable,
#                                              ck_pin_already_alt0,
#                                              ck_pin_refused,
#                                              ck_pin_readback_wrong
#   configuration fails (pin restored by the
#     hook) / enable readback wrong            ck_config_fails_pin_restored,
#                                              ck_enable_readback_wrong
#   frequency off, boundary, measurement
#     fails                                    ck_counter_off,
#                                              ck_tolerance_boundary,
#                                              ck_measurement_fails
#   GP0 busy after stop, not as found,
#     unload fails, reload fails               ck_stop_busy, ck_not_as_found,
#                                              ck_unload_fails, ck_reload_fails
#
# tools/auxspi-loop.sh
#   usage, root, dry run                       ax_usage_and_root, ax_dry_run
#   pin not alt4 / unreadable (exit 3)         ax_pin_not_alt4,
#                                              ax_pin_unreadable
#   rpiauxspi / spigen load fails, spigen
#     already loaded                           ax_load_fails,
#                                              ax_spigen_load_fails,
#                                              ax_spigen_already_loaded
#   no spigen node                             ax_no_device
#   -w no wire: pass, wrong byte, pull lost on
#     alt4, gpioctl fails, pin restored, dry run ax_nowire_pass,
#                                              ax_nowire_wrong_byte,
#                                              ax_nowire_pull_lost_on_alt4,
#                                              ax_nowire_gpioctl_fails,
#                                              ax_nowire_restores_on_stop,
#                                              ax_nowire_dry_run
#   -a activity: pass, no edges, measurement
#     fails                                    ax_activity_pass,
#                                              ax_activity_no_edges,
#                                              ax_activity_measurement_fails
#   -s soft wire: pass, options, mirror start
#     refused, wrong bytes, report unusable
#     (not done, not a number), softwire load /
#     unload fails, -s with -w (usage), dry run,
#     mirror stopped on an early exit          ax_softwire_pass, ax_softwire_options,
#                                              ax_softwire_without_mirror_no_echo,
#                                              ax_softwire_wrong_bytes,
#                                              ax_softwire_late_mirror_repeats,
#                                              ax_softwire_late_mirror_gives_up,
#                                              ax_softwire_mirror_in_time_no_repeat,
#                                              ax_softwire_report_unusable,
#                                              ax_softwire_load_fails,
#                                              ax_softwire_unload_fails,
#                                              ax_softwire_with_wire_option_is_usage,
#                                              ax_softwire_dry_run,
#                                              ax_softwire_stopped_early_stops_mirror
#   echo equal, 0x-prefixed output, mismatch,
#     spi(8) fails                             ax_pass,
#                                              ax_spi_output_with_0x_prefix,
#                                              ax_echo_mismatch_in_one_mode,
#                                              ax_spi_fails
#   uart state changes in the cycles, cycle
#     unload fails                             ax_uart_state_changes_in_cycles,
#                                              ax_cycle_unload_fails
#
# tools/bscs-loop.sh
#   usage, address and half period range,
#     settle, root, dry run                    bs_usage_and_root, bs_dry_run
#   pass, other address and half period        bs_pass, bs_options_and_speed
#   a pin is an output (exit 3), pins or
#     functions unreadable                     bs_pin_is_output, bs_pins_unreadable
#   rpibscs / softwire load fails, pins of
#     the two disagree, half period refused    bs_load_failures, bs_pins_disagree,
#                                              bs_half_period_refused
#   alt3 not taken (pins restored), address /
#     enable refused (slave off, pins back)    bs_pins_not_alt3_restores,
#                                              bs_address_and_enable_refused
#   slave does not ack, softwire refuses the
#     command, bus error, bytes lost both ways,
#     any address acked, counters stand still  bs_slave_does_not_ack,
#                                              bs_softwire_refuses_commands,
#                                              bs_bus_error, bs_bytes_lost,
#                                              bs_address_matches_wrong_address,
#                                              bs_counters_stand_still
#   disable refused                            bs_disable_refused
#   cycles fail, cycle hooks fail, unload fails bs_cycles_fail,
#                                              bs_cycle_hooks_see_a_change
#   pins not restored                          bs_pins_not_restored
#
# tools/pwm-check.sh
#   no wire (sampling): pass, pin not on an
#     alternate function, owner, failed run    pw_sample_pass,
#                                              pw_sample_pin_not_alternate,
#                                              pw_sample_needs_owner,
#                                              pw_sample_measurement_fails
#   usage, owner, root, dry run                pw_usage_owner_root, pw_dry_run
#   node missing / disabled (exit 3) / no
#     status property / overridden             pw_node_missing,
#                                              pw_node_disabled,
#                                              pw_no_status_property,
#                                              pw_node_override
#   module load fails, not attached (exit 3),
#     mode not 0 at attach                     pw_module_load_fails,
#                                              pw_not_attached,
#                                              pw_mode_not_zero_at_attach
#   jumper pin refused (exit 3)                pw_jumper_refused
#   set fails (mode hook), frequency off,
#     duty off / boundary, measurement fails,
#     no duty keys, pwm_freq unreadable        pw_set_fails_mode_restored,
#                                              pw_frequency_off,
#                                              pw_duty_off_and_boundary,
#                                              pw_measurement_fails,
#                                              pw_no_duty_keys,
#                                              pw_pwm_freq_unreadable
#   restore fails, unload fails, load order    pw_restore_fails,
#                                              pw_unload_fails, pw_module_order
#
# tools/rtc-check.sh
#   usage, options mix, root, dry run          rt_usage_and_root, rt_dry_run
#   efirtc present / absent, time-of-day
#     warning, boottime form, clock before
#     boottime or unreadable                   rt_survey_pass, rt_no_efirtc,
#                                              rt_efirtc_only_in_boot_log,
#                                              rt_time_of_day_warning,
#                                              rt_plain_boottime_number,
#                                              rt_clock_before_boottime
#   -w: ok, owner missing, disable_rtc_set 1
#     (exit 3), file unwritable, SETTIME error rt_write_pass,
#                                              rt_write_needs_owner,
#                                              rt_write_refused_when_disabled,
#                                              rt_write_file_unwritable,
#                                              rt_write_settime_error
#   -c: in tolerance (boundary), too far,
#     RTC lost, bad or missing file            rt_compare_pass_and_boundary,
#                                              rt_compare_drift_too_big,
#                                              rt_compare_rtc_lost,
#                                              rt_compare_bad_file
#   -b: event seen / not seen, state refused
#     or unreadable, override, owner missing   rt_button_pass,
#                                              rt_button_no_event,
#                                              rt_button_refused_state,
#                                              rt_button_override_and_owner
#
# tools/gencmd-check.sh
#   usage, root, dry run, bad numbers          gc_dry_run_and_usage
#   not a Pi 5                                 gc_not_a_pi5
#   load fails / already loaded                gc_load_fails_or_already_loaded
#   all nodes, plausible, SoC compare          gc_pass
#   nodes missing                              gc_no_nodes
#   throttled, temperature, rail limits        gc_implausible_readings
#   temperature far from SoC / tolerance /
#     unreadable SoC oid                       gc_temp_far_from_soc
#   node or cpufreq unreadable in the loop     gc_read_and_cpufreq_failures
#   dmesg error line; fan stopped / unknown    gc_dmesg_and_fan
#
# tools/nvme-check.sh
#   usage, bad device, bad numbers, root, dry  nv_usage_and_root, nv_dry_run
#   survey ok; no pcib; empty bus, devlist
#     fails, no link line                      nv_survey_pass, nv_no_pcib,
#                                              nv_empty_bus
#   -w -y: read ok, minimum speed (boundary),
#     owner missing, no device node, dd fails,
#     no summary line                          nv_read_pass, nv_read_min_speed,
#                                              nv_read_needs_owner_and_node,
#                                              nv_read_dd_fails_or_no_summary
#
# tools/wlon-cycle.sh
#   dry run, usage, bad seconds, not root      wc_dry_run, wc_usage_and_root
#   launcher: both jobs started, old logs and
#     net-ok removed                           wc_launch_starts_both_jobs
#   not a Pi 5, rpigio loaded, gateway down,
#     a job still running (dead-man, run)      wc_launch_refused
#   stale pid file, a daemon fails (first,
#     second), directory cannot be made        wc_launch_stale_pid_file_and_daemon_failure
#   dead-man: net-ok, gateway answers, restart wc_deadman
#   run: pass, module and country override     wc_run_pass,
#                                              wc_run_country_and_module_overrides
#   second recovery, network stays down        wc_run_second_recovery,
#                                              wc_run_network_stays_down
#   rpigio loaded, kldload fails, no WL_ON
#     node (name, unit), pin not 1, unreadable wc_run_refusals
#   rpigio state unreadable                    wc_run_unreadable_state
#   other gpioc nodes, no device directory     wc_run_skips_other_nodes
#
# Makefile install / uninstall (stub module Makefiles and kldxref)
#   KMODDIR created before the module loop     mk_install_creates_kmoddir
#   kldxref reruns while other .ko remain      mk_uninstall_keeps_hints_for_others
#   no .ko left: hints removed                 mk_uninstall_removes_hints_when_empty
#   kldxref absent: skipped quietly            mk_uninstall_without_kldxref
#
# tools/phase5-power.sh
#   usage (bad flags), env                     p5_usage, p5_usage_cycles
#   not root                                   p5_notroot
#   rpipower load fails, no domains            p5_load_fails, p5_no_domains
#   id/state/settle_us unreadable              p5_field_unreadable
#   allow_control 1 in the read-only run       p5_control_on_in_readonly
#   state changes between cycles, unload fails p5_state_changes_between_cycles,
#                                              p5_cycle_unload_fails
#   read-only run writes nothing               p5_pass
#   --toggle: sdcard refused, owner missing    p5_toggle_refused,
#                                              p5_toggle_needs_owner
#   kenv: none before (unset at exit), prior
#     value restored, kenv fails               p5_toggle_pass_no_prior_kenv,
#                                              p5_toggle_restores_prior_kenv,
#                                              p5_toggle_kenv_fails
#   unknown domain, allow_control not 1        p5_toggle_unknown_domain,
#                                              p5_toggle_control_not_on
#   state unreadable                           p5_toggle_state_unreadable
#   first switch: failed, EIO with state kept
#     (refused, exit 3), EIO with state moved,
#     taken but readback wrong, off -> on -> off p5_toggle_write_refused_and_readback,
#                                              p5_toggle_refused_by_firmware,
#                                              p5_toggle_eio_but_state_moved,
#                                              p5_toggle_switch_not_taken,
#                                              p5_toggle_off_domain_on_and_back
#   no DOMAIN: Zero 2 W, Pi 4, unknown board   p5_toggle_default_zero2w,
#                                              p5_toggle_default_pi4_refused,
#                                              p5_toggle_default_unknown_board
#   state not put back, unload / reload fail   p5_toggle_not_restored,
#                                              p5_toggle_unload_and_reload_fail

here=$(cd "$(dirname "$0")" && pwd)
tools=$here/../tools
work=$(mktemp -d "${TMPDIR:-/tmp}/rpisoc-tools-test.XXXXXX") || exit 1
cleanup() {
	for pid in $(cat "$work/state/pids" 2>/dev/null); do kill -9 "$pid" 2>/dev/null; done
	rm -rf "$work"
}
trap cleanup EXIT
: >"$work/results"

. "$here/tools_harness.sh"
for f in "$here"/tools_cases/*.sh; do
	. "$f"
done

for fn in $(sed -n 's/^\(case_[A-Za-z0-9_]*\)().*/\1/p' "$here"/tools_cases/*.sh); do
	runCase "$fn"
done

okN=$(grep -c '^ok ' "$work/results")
failN=$(grep -c '^FAIL ' "$work/results")
printf 'test_tools: %s assertions passed, %s failed\n' "$okN" "$failN"
[ "$failN" -eq 0 ]
