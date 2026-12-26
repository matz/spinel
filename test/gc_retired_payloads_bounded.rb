# spinel: not-cruby -- GC.stat["retired_bytes"] and ["threshold"] are Spinel's own counters; CRuby has neither
# A String that grows past its payload moves to a fresh block and retires the
# old one, which only a full cycle frees. A full cycle used to become due once
# the retired blocks passed a fixed 16 MB, so a program with a few MB live
# that builds each page by appending held up to 16 MB of retired blocks on top
# of its trigger, counted nowhere. The budget is now the trigger (or twice the
# old generation's live bytes, where that is more).
#
# Asserted as properties: the byte counts depend on the allocator's tuning.

PIECE = "<li>" + ("x" * 90) + "</li>"
keep = []
2000.times { keep << ("k" * 1000) }   # about 2 MB live

peak = 0
i = 0
while i < 40_000
  s = +""
  100.times { s << PIECE }            # a 10 KB page grown by appending
  keep[i % 2000] = s if i % 50 == 0
  if i % 200 == 0
    r = GC.stat["retired_bytes"]
    peak = r if r > peak
  end
  i += 1
end

# Pages were retired, and full cycles freed them long before 16 MB piled up.
p peak > 0
p peak < 8 * 1024 * 1024
p GC.stat["full_runs"] > 0
p keep.length
