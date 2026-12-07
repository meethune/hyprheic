#!/usr/bin/env bash
set -euo pipefail

helper=$1
export HYPRHEIC_INSTANCE_SIGNATURE=0123456789abcdef0123456789abcdef01234567_1234567890_123
export HYPRLAND_INSTANCE_SIGNATURE=fedcba9876543210fedcba9876543210fedcba98_1234567890_456
export TEST_SIGNATURE=$HYPRHEIC_INSTANCE_SIGNATURE
export TEST_TOKEN=0123456789abcdef0123456789abcdef:17
work=$(mktemp -d "${TMPDIR:-.}/hyprheic-service.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TEST_CALLS=$work/calls

run_case() {
    local scenario=$1 expected=$2 message=$3
    shift 3
    export TEST_SCENARIO=$scenario
    : > "$TEST_CALLS"
    local status=0 output
    output=$(env "$@" "$helper" 2>&1) || status=$?
    if [[ $status != "$expected" || $output != *"$message"* || ( $expected != 0 && $output == *'scheduled refresh completed'* ) ]]; then
        printf 'Scenario %s: exit %s, output: %s\n' "$scenario" "$status" "$output" >&2
        return 1
    fi
    mapfile -t calls < "$TEST_CALLS"
    case $scenario in
        unset|numeric|malformed) [[ ${#calls[@]} == 0 ]] ;;
        stale|unavailable|busy|bad-token|overflow-token|blocked) [[ ${#calls[@]} == 1 && ${calls[0]} == refresh ]] ;;
        success) [[ ${#calls[@]} == 3 && ${calls[0]} == refresh && ${calls[1]} == status && ${calls[2]} == status ]] ;;
        late-success) [[ ${#calls[@]} == 2 && ${calls[0]} == refresh && ${calls[1]} == status ]] ;;
        *) [[ ${#calls[@]} -gt 1 && ${calls[0]} == refresh ]] ;;
    esac
}

run_case success 0 'scheduled refresh completed'
run_case success 0 'scheduled refresh completed' TEST_TOKEN="${TEST_TOKEN%:*}:18446744073709551615"
archive_signature=unknown_1234567890_123
run_case success 0 'scheduled refresh completed' HYPRHEIC_INSTANCE_SIGNATURE="$archive_signature" TEST_SIGNATURE="$archive_signature"
run_case unset 1 'no Hyprland instance selected' HYPRHEIC_INSTANCE_SIGNATURE=
run_case numeric 1 'invalid Hyprland instance signature' HYPRHEIC_INSTANCE_SIGNATURE=0
run_case malformed 1 'invalid Hyprland instance signature' HYPRHEIC_INSTANCE_SIGNATURE=unknown_1234567890
run_case malformed 1 'invalid Hyprland instance signature' HYPRHEIC_INSTANCE_SIGNATURE=unknown_1234567890_other
run_case stale 1 'refresh request could not be sent'
run_case unavailable 1 'refresh request was rejected'
run_case busy 1 'refresh request was rejected: busy'
run_case bad-token 1 'refresh request was rejected'
run_case overflow-token 1 'refresh request was rejected'
run_case failed 1 'failed DP-2: unusable timetable'
run_case unknown 1 'unexpected refresh status'
run_case superseded 1 'refresh was superseded'
run_case pending 1 'timed out waiting for refresh'
run_case blocked 1 'refresh request could not be sent'

helper=$2
# Both IPC calls would finish within a fresh budget, but not within one shared deadline.
run_case late-success 1 'timed out waiting for refresh'
