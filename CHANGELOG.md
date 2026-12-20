# QuickShare changelog

## v0.7

- Fast Init scanning resumes automatically after Linux wakes from sleep or Bluetooth is turned back on.
- Outgoing Linux TCP connections over Wi-Fi LAN and Wi-Fi hotspot now support cancellation and connection timeouts.
- Linux Wi-Fi Direct is disabled and reports itself as unavailable. Wi-Fi Aware and file sync use compatibility stubs on Linux.
- Updated the Linux platform to match upstream Nearby's executor, locking, and analytics interfaces. Linux sharing continues to use a no-op analytics recorder.
- Merged upstream Nearby fixes for transfer cancellation, cleanup of incomplete incoming files, and handling of empty file attachments.

[Full changes since v0.6](https://github.com/kidfromjupiter/nearby/compare/v0.6...v0.7)
