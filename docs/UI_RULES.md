# UI rules (checked on every screenshot by tools/ui_audit.py)

1. Text never overlaps other text, knobs, buttons, LEDs, meters or frame lines.
2. Everything inside a panel or screen keeps clear space from its edges: text at least 3 px,
   other parts (knobs, LEDs, bars) at least 2 px. Panels register themselves with
   `audit_panel()`, and the audit reports anything closer as "too close to ... edge".
3. Rows of controls sit on one grid with even spacing. A row with fewer controls is centred in
   the free space, never pushed to one side.
4. Centred labels are measured from the pixels and must be centred to within 1 px.
5. Nothing is cut off or leaves the screen.
6. Every change gets the automatic audit on all scripts plus a zoomed-in look at the screenshots.
