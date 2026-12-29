#!/bin/bash
# Prepares this machine for a benchmark run and puts it back afterwards.
#
#   sudo scripts/bench_machine.sh on      # after every reboot, before benchmarks
#   scripts/bench_machine.sh status       # check; no root needed
#   sudo scripts/bench_machine.sh off     # restore what "on" changed
#
# "on" changes only what is lost at reboot anyway (power profile, turbo, CPU frequency, device
# interrupts, perf access) and saves the previous values to /run, which is also cleared at reboot. Core
# isolation itself is a boot parameter (isolcpus=2,10 nohz_full=2,10 rcu_nocbs=2,10) and is
# only checked here. See benchmarks/README.md.
#
# Which CPUs: the boot parameter decides. The benchmark runs on the first isolated CPU; the
# other hardware threads of the same physical core (its SMT siblings) stay idle, so that they
# share none of the core's caches and units with it. The siblings come from the CPU topology:
# one on x86 with hyperthreading, none without it (or on an Intel efficiency core), up to seven
# on IBM POWER or SPARC. BENCH_CPU=N in the environment overrides the first isolated CPU.
set -euo pipefail

STATE_FILE=/run/zecap-bench-machine.state
PSTATE=/sys/devices/system/cpu/intel_pstate
PERF_PARANOID=/proc/sys/kernel/perf_event_paranoid
# Lets a user count CPU events (cycles, instructions, branch misses) of their own processes with
# `perf stat`, kernel side included. Ubuntu's default, 4, allows nothing without root.
PERF_PARANOID_FOR_BENCH=1

cpufreq() { echo "/sys/devices/system/cpu/cpu$1/cpufreq"; }

# A kernel CPU list such as "2,10" or "0-3,8", one CPU per line.
expand_list() {
    local part parts
    IFS=, read -ra parts <<<"$1"
    for part in "${parts[@]}"; do
        [[ -z $part ]] && continue
        if [[ $part == *-* ]]; then seq "${part%-*}" "${part#*-}"; else echo "$part"; fi
    done
}

# Whether CPU $1 is in the kernel CPU list $2.
in_list() { expand_list "$2" | grep -qx "$1"; }

ISOLATED=$(cat /sys/devices/system/cpu/isolated)
if [[ -n ${BENCH_CPU:-} ]]; then
    BENCH_CPU_FROM="set by BENCH_CPU"
else
    BENCH_CPU=$(expand_list "$ISOLATED" | head -n1)
    BENCH_CPU_FROM="the first of isolcpus"
fi
if [[ -z $BENCH_CPU ]]; then
    echo "No isolated CPUs: boot with isolcpus=... (see the header), or set BENCH_CPU=N." >&2
    exit 1
fi
SIBLINGS=$(expand_list "$(cat "/sys/devices/system/cpu/cpu$BENCH_CPU/topology/thread_siblings_list")" |
    grep -vx "$BENCH_CPU" | tr '\n' ' ' || true)
SIBLINGS=${SIBLINGS% }
# The CPUs of the benchmark's physical core, the benchmark CPU first: space-separated for
# loops, and comma-separated as the kernel writes its lists.
CORE_CPUS="$BENCH_CPU${SIBLINGS:+ $SIBLINGS}"
CORE_LIST=${CORE_CPUS// /,}

in_core() { [[ " $CORE_CPUS " == *" $1 "* ]]; }

ok() { echo "  ok   $*"; }
bad() { echo "  FAIL $*"; }
note() { echo "  note $*"; }

require_root() {
    if [[ $EUID -ne 0 ]]; then
        echo "Run with sudo: sudo $0 $1" >&2
        exit 1
    fi
}

power_profile() { powerprofilesctl get 2>/dev/null || echo unknown; }

set_power_profile() {
    # powerprofilesctl talks to the daemon over D-Bus; as root it needs no session.
    powerprofilesctl set "$1"
    sleep 1 # the firmware profile and the frequency limits follow with a short delay
}

# All online CPUs outside the benchmark core, comma-separated.
other_cpus() {
    local cpu out=""
    for cpu in $(expand_list "$(cat /sys/devices/system/cpu/online)"); do
        in_core "$cpu" || out+="$cpu,"
    done
    echo "${out%,}"
}

# Device interrupts the kernel currently delivers to a CPU of the benchmark core.
irqs_on_core() {
    local irq cpu
    for irq in /proc/irq/[0-9]*; do
        for cpu in $(expand_list "$(cat "$irq/effective_affinity_list" 2>/dev/null)"); do
            if in_core "$cpu"; then
                echo "${irq##*/}"
                break
            fi
        done
    done
}

irq_name() { grep -E "^ *$1:" /proc/interrupts | awk '{print $NF}'; }

cmd_on() {
    require_root on
    if [[ -e $STATE_FILE ]]; then
        echo "Already on (state in $STATE_FILE). Run '$0 off' first to save a fresh state." >&2
        exit 1
    fi

    # Save what we change, to restore it in "off".
    local cpu
    {
        echo "profile=$(power_profile)"
        echo "no_turbo=$(cat $PSTATE/no_turbo)"
        echo "perf_paranoid=$(cat $PERF_PARANOID)"
        for cpu in $CORE_CPUS; do
            echo "governor_$cpu=$(cat "$(cpufreq "$cpu")/scaling_governor")"
            echo "min_$cpu=$(cat "$(cpufreq "$cpu")/scaling_min_freq")"
            echo "max_$cpu=$(cat "$(cpufreq "$cpu")/scaling_max_freq")"
        done
    } >"$STATE_FILE"

    # 1. The power profile first: in power-saver the CPU keeps its frequency low, and switching
    #    the profile may switch turbo back on.
    set_power_profile performance
    # 2. No turbo: a fixed base frequency instead of one that floats with temperature.
    echo 1 >$PSTATE/no_turbo
    # 3. Pin the benchmark core at that base frequency, with no ramp-up.
    local dir top
    for cpu in $CORE_CPUS; do
        dir=$(cpufreq "$cpu")
        echo performance >"$dir/scaling_governor"
        top=$(cat "$dir/cpuinfo_max_freq")
        echo "$top" >"$dir/scaling_max_freq"
        echo "$top" >"$dir/scaling_min_freq"
    done
    # 4. Move device interrupts off the core where the kernel allows it. Per-queue (managed)
    #    interrupts, such as the disk's queues, refuse and stay; see status.
    local others irq list
    others=$(other_cpus)
    for irq in $(irqs_on_core); do
        list=$(cat "/proc/irq/$irq/smp_affinity_list")
        if echo "$others" >"/proc/irq/$irq/smp_affinity_list" 2>/dev/null; then
            echo "irq_$irq=$list" >>"$STATE_FILE"
        fi
    done

    # 5. Let perf count events without root, to see where cycles go.
    echo $PERF_PARANOID_FOR_BENCH >$PERF_PARANOID

    echo "Prepared. Previous state saved to $STATE_FILE."
    cmd_status
}

cmd_off() {
    require_root off
    if [[ ! -e $STATE_FILE ]]; then
        echo "Nothing to restore: $STATE_FILE is missing (never on, or rebooted since)." >&2
        exit 1
    fi
    # shellcheck disable=SC1090
    source "$STATE_FILE"

    echo "$no_turbo" >$PSTATE/no_turbo
    # Absent from a state saved before "on" handled perf.
    if [[ -n ${perf_paranoid:-} ]]; then
        echo "$perf_paranoid" >$PERF_PARANOID
    fi
    local key value dir min max governor
    while IFS='=' read -r key value; do
        case $key in
        governor_*)
            echo "$value" >"$(cpufreq "${key#governor_}")/scaling_governor"
            ;;
        min_*)
            # Lower the minimum first, so that it never exceeds the maximum on the way.
            echo "$value" >"$(cpufreq "${key#min_}")/scaling_min_freq"
            ;;
        esac
    done <"$STATE_FILE"
    while IFS='=' read -r key value; do
        case $key in
        max_*)
            # Turning turbo back on does not raise a maximum clamped while it was off: set it.
            echo "$value" >"$(cpufreq "${key#max_}")/scaling_max_freq"
            ;;
        irq_*)
            echo "$value" >"/proc/irq/${key#irq_}/smp_affinity_list" 2>/dev/null || true
            ;;
        esac
    done <"$STATE_FILE"
    if [[ $profile != unknown ]]; then
        set_power_profile "$profile"
    fi
    rm -f "$STATE_FILE"
    echo "Restored: profile $profile, no_turbo $no_turbo, perf_event_paranoid ${perf_paranoid:-unchanged}."
}

cmd_status() {
    local isolated nohz cmdline rcu cpu
    isolated=$(cat /sys/devices/system/cpu/isolated)
    nohz=$(cat /sys/devices/system/cpu/nohz_full 2>/dev/null || echo "")
    cmdline=$(cat /proc/cmdline)
    rcu=$(grep -o 'rcu_nocbs=[^ ]*' <<<"$cmdline" | cut -d= -f2 || true)
    # The flags before the CPU list in isolcpus=managed_irq,domain,2,10, if any.
    local isolated_flags
    isolated_flags=$(grep -o 'isolcpus=[^ ]*' <<<"$cmdline" | cut -d= -f2 || true)

    echo "Isolation (boot parameters):"
    echo "  benchmark CPU $BENCH_CPU (${BENCH_CPU_FROM}); idle SMT siblings: ${SIBLINGS:-none} (from the CPU topology)"
    echo "  run benchmarks with: taskset -c $BENCH_CPU ..."
    local name list missing
    for name in isolcpus nohz_full rcu_nocbs; do
        case $name in
        isolcpus) list=$isolated ;;
        nohz_full) list=$nohz ;;
        rcu_nocbs) list=$rcu ;;
        esac
        missing=""
        for cpu in $CORE_CPUS; do
            in_list "$cpu" "$list" || missing+="$cpu,"
        done
        if [[ -z $missing ]]; then
            ok "$name: $list"
        else
            bad "$name: '${list}' lacks ${missing%,}"
        fi
    done

    echo "Frequency:"
    local profile platform no_turbo dir
    profile=$(power_profile)
    platform=$(cat /sys/firmware/acpi/platform_profile 2>/dev/null || echo n/a)
    no_turbo=$(cat $PSTATE/no_turbo)
    dir=$(cpufreq "$BENCH_CPU")
    [[ $profile == performance ]] && ok "power profile: $profile (firmware: $platform)" \
        || bad "power profile: $profile (firmware: $platform), want performance"
    [[ $no_turbo == 1 ]] && ok "turbo off" || bad "turbo on"
    local gov min max top
    gov=$(cat "$dir/scaling_governor")
    min=$(cat "$dir/scaling_min_freq") max=$(cat "$dir/scaling_max_freq") top=$(cat "$dir/cpuinfo_max_freq")
    [[ $gov == performance ]] && ok "CPU $BENCH_CPU governor: $gov" || bad "CPU $BENCH_CPU governor: $gov"
    if [[ $min == "$max" && $max == "$top" ]]; then
        ok "CPU $BENCH_CPU pinned at $((top / 1000)) MHz"
    else
        bad "CPU $BENCH_CPU not pinned: min $((min / 1000)), max $((max / 1000)), top $((top / 1000)) MHz"
    fi
    # The base the CPU itself reports, which the firmware may set below the one in its name
    # (2.0 GHz on the ThinkPad X1 Extreme Gen 3, for an i9-10885H "@ 2.40GHz").
    local base
    base=$(cat "$dir/base_frequency" 2>/dev/null || echo 0)
    if ((top < base)); then
        bad "top frequency $((top / 1000)) MHz is below the CPU's base $((base / 1000)) MHz: something caps it"
    fi

    echo "Tools:"
    local paranoid
    paranoid=$(cat $PERF_PARANOID)
    if ((paranoid <= PERF_PARANOID_FOR_BENCH)); then
        ok "perf stat allowed without root (perf_event_paranoid $paranoid)"
    else
        bad "perf stat needs root (perf_event_paranoid $paranoid, 'on' sets $PERF_PARANOID_FOR_BENCH)"
    fi

    echo "What else runs there:"
    local procs
    # User-space processes on the core's CPUs; per-CPU kernel threads show as [name].
    procs=$(ps -eo pid=,psr=,args= | awk -v cpus="$CORE_CPUS" '
        BEGIN { n = split(cpus, c, " "); for (i = 1; i <= n; i++) core[c[i]] = 1 }
        ($2 in core) && $3 !~ /^\[/ { print "pid " $1 " on CPU " $2 ": " $3 }')
    [[ -z $procs ]] && ok "no user-space processes on CPUs $CORE_LIST" || { bad "user-space processes:"; echo "$procs" | sed 's/^/      /'; }

    local irq stuck=""
    for irq in $(irqs_on_core); do
        stuck+="$irq $(irq_name "$irq") (CPU $(cat "/proc/irq/$irq/effective_affinity_list")); "
    done
    if [[ -z $stuck ]]; then
        ok "no device interrupts bound to CPUs $CORE_LIST"
    else
        note "device interrupts bound to CPUs $CORE_LIST: ${stuck%; }"
        note "  'on' moves those it can; per-queue (managed) ones refuse and stay."
        if [[ $isolated_flags == *managed_irq* ]]; then
            # managed_irq is best effort: it steers an interrupt away only when its mask also
            # holds a CPU outside the isolated ones. A device with one queue per CPU (nvme) has
            # a mask of exactly that CPU, and the queue serves only I/O issued from it.
            note "  isolcpus has managed_irq, so these are queues that belong to that CPU alone:"
            note "  they fire only for I/O issued from it (nvme: disk I/O by the benchmark itself)."
        else
            note "  The disk's (nvme) fire only for disk I/O issued from that CPU, that is by the"
            note "  benchmark itself. For any other, keep that device quiet during the run, or boot"
            note "  with isolcpus=managed_irq,domain,$CORE_LIST"
        fi
    fi

    # What actually arrives: interrupts on the core's CPUs over a few seconds. The columns of
    # /proc/interrupts are found by the header (CPU0 CPU1 ...), as offline CPUs have none.
    local seconds=3
    echo "Interrupts that arrived in $seconds s (CPU ${CORE_CPUS// / \/ CPU }):"
    local before arrived
    before=$(cat /proc/interrupts)
    sleep $seconds
    arrived=$(awk -v cpus="$CORE_CPUS" '
        BEGIN { n = split(cpus, c, " ") }
        FNR == 1 { for (i = 1; i <= NF; i++) field[$i] = i + 1; next } # a row starts with "N:"
        NR == FNR { for (j = 1; j <= n; j++) old[$1, j] = $(field["CPU" c[j]]); next }
        {
            changed = 0; counts = ""
            for (j = 1; j <= n; j++) {
                d = $(field["CPU" c[j]]) - old[$1, j]
                if (d > 0) changed = 1
                counts = counts (j > 1 ? " / " : "") d
            }
            if (!changed) next
            name = $NF
            if ($1 !~ /^[0-9]+:$/) { name = ""; for (i = NF; i > 0 && $i !~ /^[0-9]+$/; i--) name = $i " " name }
            print $1, counts, " " name
        }' <(echo "$before") /proc/interrupts)
    if [[ -z $arrived ]]; then
        ok "none"
    else
        echo "$arrived" | sed 's/^/      /'
        note "a few per second are harmless (each costs microseconds in a 0.2 s repetition);"
        note "  hundreds mean the network or the disk is busy"
    fi
}

case "${1:-}" in
on) cmd_on ;;
off) cmd_off ;;
status) cmd_status ;;
*)
    echo "Usage: sudo $0 on | sudo $0 off | $0 status" >&2
    exit 1
    ;;
esac
