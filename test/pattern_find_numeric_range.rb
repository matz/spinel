# Find windows present boxed elements even on a typed Float array.
p(case [1.5]; in [*, 1..3, *] then :hit; else :miss; end)
p(case [3.5]; in [*, 1..3, *] then :hit; else :miss; end)
p(case [nil]; in [*, 0..3, *] then :hit; else :miss; end)

# A mixed array must also keep scanning after the first two misses.
p(case [nil, 3.5, 1.5]; in [*, 1..3, *] then :hit; else :miss; end)

# A non-number cannot match as its numeric conversion. Bind the winning window.
case [nil, "2", 3.5, 1.5, :end]
in [*before, 1..3, *after]
  p before, after
else
  p :miss
end

# Fractional bounds, open sides and exclusive ends use the same test.
p(case [1.25]; in [*, 1.5..3.5, *] then :hit; else :miss; end)
p(case [1.5]; in [*, 1.5...3.5, *] then :hit; else :miss; end)
p(case [3.5]; in [*, 1.5...3.5, *] then :hit; else :miss; end)
p(case [nil, 1.5]; in [*, ..1.5, *] then :hit; else :miss; end)
p(case [1.5]; in [*, 1.5.., *] then :hit; else :miss; end)
p(case [1.75]; in [*, 1..1.5, *] then :hit; else :miss; end)

# Typed nullable numbers and non-numeric subjects must not match as zero.
p(case [1, 2][5]; in 0..2 then :hit; else :miss; end)
p(case [1.5, 2.5][5]; in 0.0..2.0 then :hit; else :miss; end)
p(case false; in 0..1 then :hit; else :miss; end)
