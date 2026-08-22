# YSL Second-Hand Bag Watcher

A 24/7 watcher that scans second-hand luxury marketplaces for a **men's Yves Saint Laurent /
Saint Laurent black leather bag** — shoulder bag, messenger/crossbody, satchel, or duffel — priced
**at or under 4,000 NIS**, and alerts the owner (push + email) the moment a new match appears with
a direct link.

"24/7" in practice means an automatic **hourly** sweep. Between sweeps nothing runs — each sweep is
a fresh check of live listings.

## How it works

A scheduled **Routine** fires on a cron (`0 * * * *`, hourly). Each firing spins up a fresh session that:

1. reads already-seen listings from [`seen.json`](./seen.json),
2. searches the sources in [`config.yaml`](./config.yaml) + fresh keyword queries,
3. filters to men's black-leather YSL shoulder/messenger/satchel/duffel bags, second-hand, ≤ 4000 NIS,
4. drops anything already alerted,
5. sends a **push + email digest** of new matches (title, price in original currency + ≈NIS, condition, link), and
6. logs the new listing URLs back to `seen.json` so they're never repeated.

The exact procedure lives in [`runbook.md`](./runbook.md).

## Sources checked

- **International resale:** Vestiaire Collective, FASHIONPHILE, The RealReal, Rebag, eBay, Grailed.
- **Israel-local:** Yad2, Facebook Marketplace (Israel).

International listings get a "+ shipping/import to IL" note when the landed cost is likely to push
past the cap, so the 4000 NIS ceiling stays meaningful.

## Changing it

- **What it looks for** (styles, color, price cap, sources) → edit [`config.yaml`](./config.yaml).
- **The procedure** → edit [`runbook.md`](./runbook.md) and the Routine prompt.
- **How often / pause / resume** → change or disable the scheduled Routine (see below).

## The Routine

Managed as a scheduled trigger (Routine) on this account, `trig_015kCw3TmBqvAQab4iUHb5g2`,
cadence hourly. It fires into the owner's watcher session (which holds the Gmail connector) and
**emails the digest directly to `omribehr@gmail.com`** via Gmail — this is the confirmed alert
channel. (An earlier design used fresh per-run sessions + the platform notification channel, but
this org doesn't grant those sessions Gmail and that channel didn't deliver, so email now goes
through the Gmail connector instead.) Push depends on the Claude mobile app being installed and
signed in; email is the reliable channel. Disable the Routine to pause; re-enable to resume.
