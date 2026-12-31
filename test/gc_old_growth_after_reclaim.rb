# Keep a large live set and replace a smaller ring of buffers. After
# a full collection clears the first round of promoted garbage, measure
# how much accumulates before the next full collection.
base = Array.new(8000) { |i| Array.new(1000, i.to_f) }
GC.start
slots = Array.new(1000)
peak = 0
450.times do |round|
  GC.start if round == 70
  500.times { |i| slots[(round * 500 + i) % slots.size] = Array.new(1000, i.to_f) }
  stat = GC.stat
  if round >= 70 && stat.key?("old_bytes")
    old = stat["old_bytes"]
    peak = old if old > peak
  end
end
p base.last.last, slots.last.last
p !ENV["SPINEL_GC_FULL_INTERVAL"].nil? || peak < 125_000_000
