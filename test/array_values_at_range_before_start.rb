# A values_at Range whose begin lies before the start is a RangeError
def try
  p yield
rescue RangeError => e
  p e
end
try { [1, 2].values_at(-5..6) }
try { [1, 2].values_at(-3..0) }
try { [1, 2].values_at(-5...) }
try { [1, 2].values_at(0, -3...1) }
try { ["a", "b"].values_at(-5..1) }
try { [1.5, 2.5].values_at(-5..1) }
try { [1, "a"].values_at(-5..1) }
try { [1, 2].values_at(-2..-5) }
try { [1, 2].values_at(..-5) }
try { [1, 2].values_at(-2..3) }
try { [1, 2].values_at(5..6) }
