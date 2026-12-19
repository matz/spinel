# A Float limit alone makes Integer#step yield Floats only when finite.
def walk(limit)
  1.step(limit, 2) { |v| p v; break if v > 3 }
end

walk(Float::INFINITY)
walk(3.0)
1.step(-Float::INFINITY, -2) { |v| p v; break if v < 0 }
1.step(Float::INFINITY) { |v| p v; break }
1.step(Float::INFINITY, 2.0) { |v| p v; break }
1.step(1e400) { |v| p v; break }
