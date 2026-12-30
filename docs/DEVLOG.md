# Development log

## 2026-12-30
* Disc analysed, in-place translation chosen, translator and runtime written; menu and levels run in PPSSPP.
* Crash when a crate drops: eight pointers to texts looked like short strings and were not moved. Rule: a word of .data that
  leads exactly to the start of a text is an address.
* PSPLink did not answer: PC and PSP side were from July 2025. Updated both to 4.0.1.
* First start on the real PSP froze it right after SetupThread. Cause: the stack pointer left the thread's own stack. Fixed.
* First run on the PSP: main menu 19 to 26 fps, other menu pages down to 8, level not loaded within 100 s.
* Sampling profiler for the PSP: 37 % of the menu time was spent in the C helper for missing instructions, 17 % in vertex
  conversion.
* Frequent missing instructions are native code now: main menu 29 to 30 fps on the PSP, level loading in PPSSPP 18 -> 11 s.
* More than 99 % of the vertices converted every picture never change (menu up to 41,000, level 49,000 per picture). All sets
  are kept now: about 800 and 1,400 per picture in PPSSPP.
