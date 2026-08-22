# YSL Bag Watcher — run steps

This is exactly what each scheduled run does. The scheduled Routine's prompt is a copy of
this. Editing `config.yaml` changes the target; editing this file changes the procedure.

## Each run

1. **Load state.** Check out branch `claude/ysl-bag-price-monitor-qmq72a` and read
   `ysl-bag-monitor/seen.json`. Collect the set of already-alerted listing URLs. If git isn't
   available in the run, proceed statelessly and note in the alert that dedup was skipped.

2. **Search.** For each source URL in `config.yaml`, use WebSearch/WebFetch to pull current
   listings. Also run fresh keyword searches, e.g.:
   - `Saint Laurent men black leather shoulder bag` (site: vestiairecollective / fashionphile / therealreal / rebag / ebay / grailed)
   - `Saint Laurent men black leather messenger crossbody`
   - `Saint Laurent black leather duffel / weekender / holdall`
   - Israel: `סן לורן תיק עור שחור` and `YSL bag` on yad2.co.il; `saint laurent bag` on Facebook Marketplace Israel.

3. **Filter.** Keep a listing only if ALL are true:
   - Brand is Yves Saint Laurent / Saint Laurent / YSL.
   - It's a men's (or clearly men-usable) **black leather** bag.
   - Style is shoulder / messenger / crossbody / satchel / duffel / weekender — NOT a backpack,
     belt bag, wallet, small leather good, or a women-only style.
   - **Second-hand / pre-owned / used** (not a brand-new retail listing) unless the user later says otherwise.
   - Price is **at or under 4000 NIS**. Convert the listing's currency at the current live rate
     (re-check it each run; ~£980 / ~€1,150 / ~$1,150 as a rough guide). For international items,
     add a short "+ shipping/import to IL" note if landed cost likely exceeds the cap.

4. **Dedup.** Drop any listing whose URL is already in `seen.json`.

5. **Alert (only if there are new matches).** Produce a short digest as the run's final message —
   this becomes the push + email. For each match: **title — price (in original currency and ≈NIS) —
   condition — source — direct link.** Sort cheapest first. Keep it scannable.

6. **Save state.** Append the new listings' URLs to `seen.json`, commit with a message like
   `ysl-watch: log N new matches (YYYY-MM-DD)`, and push to
   `claude/ysl-bag-price-monitor-qmq72a`. If nothing new was found, do NOT send an alert and do
   NOT commit — just end quietly.

## Notes
- Prefer the item's own listing page as the canonical link. If a page 403s or needs login,
  include the search-results/deep link so the user can still click through.
- Prune `seen.json` occasionally (drop entries older than ~90 days) to keep it small.
- To pause: disable the Routine. To change cadence/criteria: edit `config.yaml` and the Routine.
