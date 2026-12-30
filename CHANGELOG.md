# Changelog

## 2.4.5

- Darker bold readings and more space around the vertical dividers make the footer easier to scan.

## 2.4.4

- The web page's Outside card no longer says PM2.5 twice.

## 2.4.3

- Outdoor air no longer depends on the time server. If the clock isn't set a minute after joining
  the Wi-Fi, outdoor readings are fetched anyway.
- Changing the sleep hours or CO₂ limit at night keeps last night's full report.
- When the SEN66 stops, the screen says "No current reading" above the earlier plot.

## 2.4.2

- "CO₂ is falling" and "Particles are falling" hold steady instead of flipping back and forth.
- Urgent CO₂ advice takes an open window into account.
- The web page shows when the storage isn't working and can format it.
- The footer has labels, bold values and dividers.
- The urgent headline's bar is taller.

## 2.4.1

- Fixed a boot loop on the EE05. It waits for a Wi-Fi address before starting clock sync, and the
  network stack is locked while the DNS cache is cleared.
- A failed file system mount no longer formats the data partition unless it is entirely blank.

## 2.4

- New pages: last night's report, and indoor and outdoor PM2.5 side by side.
- Room presets, editable action levels, sleep hours, choice of trend charts and three footers.
- 7-day, 30-day and 1-year archives on the web page, with overlays and event marks.
- More for Home Assistant: page selector, trends, active alerts, and window, purifier and HVAC inputs.
- SFA40 status: warming up, out of range or not responding.
