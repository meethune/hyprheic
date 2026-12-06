# Tasks

## 1. ABI guard coverage

- [x] 1.1 Add the test executable and matching-hash CTest case; run it and verify that plugin initialization returns `hyprheic` metadata.
- [x] 1.2 Register the mismatched-hash case; run it and verify that it rejects the mismatch with the rebuild diagnostic.

## 2. Integration

- [x] 2.1 Run the full Release CTest suite, then verify that `BUILD_TESTING=OFF` builds the plugin without the test executable.

## Workflow follow-up

- Archive the validated change and verify that the capability spec was published to the repo's spec workspace.
