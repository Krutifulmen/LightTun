# LightTun

Лёгкий кроссплатформенный клиент (C++20 + Dear ImGui + GLFW + libcurl) для Windows и Linux поверх ядер **sing-box** и **Xray-core**.

## Возможности
- Подписки с поддержкой Base64 и ссылок (`vless://`, `vmess://`, `trojan://`, `ss://`).
- Выбор сервера из списка (мульти-серверы в подписке).
- Чтение заголовков подписки: `Profile-Title`, `Announce` (сообщение), `Subscription-Userinfo` (трафик), `Profile-Update-Interval`.
- Сохранение настроек и автообновление подписки в фоне (`lighttun_settings.json`).
- Два режима работы:
  - **System Proxy** (реестр Windows / `gsettings` на Linux).
  - **TUN** (с запросом прав через `runas` на Windows и `pkexec` на Linux).
- Автообновление ядер `sing-box`, `Xray-core` и `wintun.dll` в `cores/` через GitHub Actions с пересборкой релизных артефактов.

## Требования для запуска TUN
- **Windows:** `sing-box.exe` (или `xray.exe`) и `wintun.dll` рядом с `LightTun.exe`, права администратора (UAC).
- **Linux:** `sing-box` рядом с `LightTun`; для запуска без постоянного ввода пароля можно выдать capability:
  ```bash
  sudo setcap cap_net_admin+ep ./sing-box
	