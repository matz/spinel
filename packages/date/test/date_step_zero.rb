# A step of 0 yields the date itself until the block leaves.
require "date"

d = Date.new(2001, 2, 3)
[d, d + 3, d - 3, d + 0.5r, DateTime.new(2001, 2, 3, 12), nil].each do |limit|
  [0, 0.0, 0r].each do |by|
    seen = []
    r = d.step(limit, by) { |x| seen << x.to_s; break :left if seen.size >= 3 }
    p [by, r, seen]
  end
end
p DateTime.new(2001, 2, 3, 4).step(d, 0) { |x| break x.hour }
p d.step(d + 3, 0).first(2).map(&:to_s)
p d.step(d + 2).map(&:day), d.step(d - 2, -1).map(&:day)
begin
  d.step(d + 3, nil) { break }
rescue ArgumentError => e
  puts e.message
end
