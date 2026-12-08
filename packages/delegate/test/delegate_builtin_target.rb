require "delegate"
# A delegator over a builtin value: method_missing hands the name on with
# `target.__send__(m, *args, **kw, &block)`, the target a value of whichever
# builtin class each delegator wraps.
def show(label)
  v = yield
  puts "#{label}: #{v.inspect}"
rescue => e
  puts "#{label}: #{e.class}"
end

a = SimpleDelegator.new([3, 1, 2])
r = SimpleDelegator.new(1..4)
s = SimpleDelegator.new("hello")
h = SimpleDelegator.new({ a: 1, b: 2 })

[a, r].each do |x|
  show("size") { x.size }
  show("map") { x.map { |v| v * 2 } }
  show("select") { x.select { |v| v > 1 } }
  show("inject") { x.inject(:+) }
  show("max") { x.max }
  show("max 2") { x.max(2) }
  show("max blk") { x.max { |p, q| q <=> p } }
  show("max 2 blk") { x.max(2) { |p, q| q <=> p } }
  show("min") { x.min }
  show("min 2") { x.min(2) }
  show("min blk") { x.min { |p, q| q <=> p } }
  show("first") { x.first }
  show("first 2") { x.first(2) }
  show("sort") { x.sort }
  show("sort blk") { x.sort { |p, q| q <=> p } }
  show("reverse") { x.reverse }
  show("include?") { x.include?(2) }
  show("count") { x.count }
  show("count 2") { x.count(2) }
  show("count blk") { x.count { |v| v > 1 } }
  show("minmax") { x.minmax }
  show("minmax blk") { x.minmax { |p, q| q <=> p } }
  show("to_a") { x.to_a }
  show("sum") { x.sum }
  show("sum 10") { x.sum(10) }
  show("sum blk") { x.sum { |v| v * 2 } }
end
show("join") { a.join("-") }
show("upcase") { s.upcase }
show("s reverse") { s.reverse }
show("s size") { s.size }
show("s include?") { s.include?("ell") }
show("s count") { s.count("l") }
show("s first") { s.first }
show("h size") { h.size }
show("h keys") { h.keys }
show("h sort") { h.sort }
show("h first") { h.first }
show("h max") { h.max }
show("h count") { h.count }
