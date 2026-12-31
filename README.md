# LightTun

Lightweight cross-platform VPN/proxy client (C++20, Dear ImGui, GLFW, libcurl) for Windows and Linux built on top of **sing-box** and **Xray-core**.

Current version: **1.0.0**

## Features
- Subscription support (Base64 and direct links: `vless://`, `vmess://`, `trojan://`, `ss://`).
- Multi-server subscriptions with optional protocol/transport details in the selector (`VLESS`, `Reality`, `XHTTP`, `WS`, `TLS`, etc.).
- Subscription headers parsing: `Profile-Title`, `Announce`, `Subscription-Userinfo`, `Profile-Update-Interval`.
- Saved subscriptions list with caching (`lighttun_settings.json`) and background auto-updates.
- Core switcher: **sing-box** and **Xray-core**.
- Connection modes: **System Proxy** and **TUN** (with UAC `runas` on Windows and `pkexec` on Linux).
- Settings menu and UI language switcher (`English` / `Russian`).
- GitHub Releases update checker for `github.com/Krutifulmen/LightTun`.
- Automated core syncing (`cores/`) and multi-platform builds via GitHub Actions.

## TUN Requirements
- **Windows:** `sing-box.exe` (or `xray.exe`) and `wintun.dll` must be placed next to `LightTun.exe`, and TUN requires Administrator privileges (UAC).
- **Linux:** `sing-box` or `xray` next to `LightTun`. To run TUN without repeated password prompts:
  ```bash
  sudo setcap cap_net_admin+ep ./sing-box


## Build
- cmake -B build -DCMAKE_BUILD_TYPE=Release
- cmake --build build --config Release

## License
​Released under the MIT license. 
Third-party cores (sing-box, Xray-core, wintun.dll) are subject to their own licenses.