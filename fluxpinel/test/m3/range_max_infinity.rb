# an infinite Float end is the maximum, and no end is an error
r = 1..Float::INFINITY
p r.max, r.minmax
p((nil..Float::INFINITY).max)
begin
  (1...Float::INFINITY).max
rescue TypeError => e
  puts e.message
end
begin
  (1..).max
rescue RangeError => e
  puts e.message
end
