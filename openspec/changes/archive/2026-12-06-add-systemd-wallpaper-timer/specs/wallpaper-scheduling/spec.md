# Wallpaper Scheduling

## Purpose

Refresh time-driven wallpapers automatically through an opt-in systemd user timer without keeping a separate daemon running.

## ADDED Requirements

### Requirement: Provide opt-in systemd user scheduling

The project SHALL provide a systemd user timer that periodically invokes a one-shot service. With a selected running instance, each invocation SHALL request a single time-only refresh from that instance. Build, test, and packaging workflows SHALL NOT enable or start the units. The project SHALL document how to set up, verify, and disable scheduling.

#### Scenario: Build or install the package
- **WHEN** the project is built, tested, or packaged, or the packaged files are installed
- **THEN** the timer is not enabled or started by that operation

#### Scenario: Run the one-shot before enabling the timer
- **GIVEN** the service has been configured for a running Hyprland instance with the plugin loaded
- **WHEN** the operator runs the one-shot manually with the timer disabled
- **THEN** it requests the same refresh the timer would request without enabling or starting the timer
- **AND** a queued request alone is not reported as a completed refresh

#### Scenario: Refresh after a missed trigger
- **WHEN** the service next runs after missing one or more timetable boundaries
- **THEN** the plugin chooses the still for the current local time, without replaying earlier transitions

### Requirement: Target only the intended Hyprland instance

The service SHALL use the explicitly selected running Hyprland instance. It SHALL NOT infer the target from monitor focus or choose another compositor when the selected instance is unavailable. An unavailable target or plugin SHALL NOT be reported as a successful refresh.

#### Scenario: More than one instance is running
- **GIVEN** the intended desktop and another Hyprland instance are running
- **WHEN** the service runs with the intended desktop selected as its target
- **THEN** only that instance receives the request

#### Scenario: The configured session has ended
- **WHEN** the target is unset or no longer running
- **THEN** the service sends no refresh to another instance and does not report a completed refresh

#### Scenario: The target does not have the plugin loaded
- **WHEN** the selected Hyprland instance does not recognize the refresh request
- **THEN** the service reports the request could not be made rather than falling back or claiming it succeeded
