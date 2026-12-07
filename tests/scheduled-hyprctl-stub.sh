#!@HYPRHEIC_BASH@
set -euo pipefail
if [[ $# != 4 || $1 != -i || $2 != "$TEST_SIGNATURE" || $3 != hyprheic ]]; then
    printf 'wrong-target-or-command\n' >> "$TEST_CALLS"
    exit 25
fi
case $4 in
    refresh)
        printf 'refresh\n' >> "$TEST_CALLS"
        case $TEST_SCENARIO in
            stale) exit 1 ;;
            unavailable) printf 'unknown request\n' ;;
            busy) printf 'busy\n' ;;
            bad-token) printf 'queued %s extra\n' "$TEST_TOKEN" ;;
            overflow-token) printf 'queued %s:18446744073709551616\n' "${TEST_TOKEN%:*}" ;;
            blocked) exec "@HYPRHEIC_SLEEP@" 10 ;;
            late-success) "@HYPRHEIC_SLEEP@" 0.55; printf 'queued %s\n' "$TEST_TOKEN" ;;
            *) printf 'queued %s\n' "$TEST_TOKEN" ;;
        esac
        ;;
    "status $TEST_TOKEN")
        printf 'status\n' >> "$TEST_CALLS"
        case $TEST_SCENARIO in
            success)
                mapfile -t calls < "$TEST_CALLS"
                if [[ ${#calls[@]} == 2 ]]; then printf 'pending\n'; else printf 'refreshed\n'; fi ;;
            late-success) "@HYPRHEIC_SLEEP@" 0.7; printf 'refreshed\n' ;;
            failed) printf 'failed DP-2: unusable timetable\n' ;;
            unknown) printf 'unknown\n' ;;
            superseded) printf 'superseded\n' ;;
            *) printf 'pending\n' ;;
        esac
        ;;
    *) printf 'wrong-token\n' >> "$TEST_CALLS"; exit 26 ;;
esac
