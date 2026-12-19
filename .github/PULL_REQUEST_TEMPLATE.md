## Summary

Describe the change and why it is needed.

## Related issue

Link the related issue, if any. Use `Closes #...` when appropriate.

## Changes

- 
- 
- 

## Validation

Describe what you tested and what could not be tested.

- [ ] The project builds successfully with `cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON` and `cmake --build build -j$(nproc)`.
- [ ] Automated tests pass with `ctest --test-dir build --output-on-failure` (or the reason they could not run is documented).
- [ ] I launched the application and verified the affected behavior.
- [ ] If device communication changed, I tested it on real hardware and documented the model, connection mode and result below.
- [ ] I checked compact and large window sizes if the UI/layout changed.
- [ ] I did not include build output, temporary files or unrelated changes.

Hardware / environment details:

```text
Distribution:
Desktop session:
Qt version:
Mouse model / connection:
```

## Notes for reviewers

Anything reviewers should pay special attention to, known limitations, or follow-up work.