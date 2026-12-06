# Plugin ABI Validation

## Purpose

Keep plugin ABI acceptance and rejection verifiable without a running Hyprland session.

## ADDED Requirements

### Requirement: Compositor-free ABI guard coverage

The automated test suite SHALL exercise initialization of the built plugin with both matching and mismatched compositor ABI hashes, without starting or connecting to Hyprland.

#### Scenario: Matching compositor ABI

- **WHEN** the test initializes the built plugin with a host ABI hash matching the plugin SDK
- **THEN** initialization returns metadata identifying the plugin as `hyprheic`

#### Scenario: Mismatched compositor ABI

- **WHEN** the test initializes the built plugin with a different host ABI hash
- **THEN** initialization rejects the mismatch
- **AND** the diagnostic tells the operator to rebuild against the running compositor
