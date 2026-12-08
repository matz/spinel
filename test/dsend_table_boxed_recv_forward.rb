# `t.__send__(m, *args, &block)` and its `**kw` form (a delegator's
# method_missing) on a receiver of more than one builtin class: the arm of
# each builtin name is the call with the rest's arguments, with the block
# where one was given, and an empty `**kw` passes nothing.
def fwd(t, m, *a, &b) = t.__send__(m, *a, &b)
def fwd_kw(t, m, *a, **kw, &b) = t.__send__(m, *a, **kw, &b)

def show(label)
  v = yield
  puts "#{label}: #{v.inspect}"
rescue => e
  puts "#{label}: #{e.class}"
end

def pick(n) = n == 0 ? [3, 1, 2] : n == 1 ? (1..4) : "hello"

3.times do |i|
  x = pick(i)
  show("size") { fwd(x, :size) }
  show("max") { fwd(x, :max) }
  show("max 2") { fwd(x, :max, 2) }
  show("max blk") { fwd(x, :max) { |p, q| q <=> p } }
  show("max 2 blk") { fwd(x, :max, 2) { |p, q| q <=> p } }
  show("min") { fwd(x, :min) }
  show("min 2") { fwd(x, :min, 2) }
  show("min blk") { fwd(x, :min) { |p, q| q <=> p } }
  show("min 2 blk") { fwd(x, :min, 2) { |p, q| q <=> p } }
  show("first") { fwd(x, :first) }
  show("first 2") { fwd(x, :first, 2) }
  show("sort") { fwd(x, :sort) }
  show("sort blk") { fwd(x, :sort) { |p, q| q <=> p } }
  show("reverse") { fwd(x, :reverse) }
  show("include?") { fwd(x, :include?, i == 2 ? "ell" : 2) }
  show("count") { fwd(x, :count) } unless i == 2
  show("count 2") { fwd(x, :count, i == 2 ? "l" : 2) }
  show("count blk") { fwd(x, :count) { |v| v > 1 } } unless i == 2
  show("minmax") { fwd(x, :minmax) }
  show("minmax blk") { fwd(x, :minmax) { |p, q| q <=> p } }
  show("sum") { fwd(x, :sum) }
  show("sum 10") { fwd(x, :sum, 10) }
  show("sum blk") { fwd(x, :sum) { |v| v * 2 } }
  show("upcase") { fwd(x, :upcase) }
end

3.times do |i|
  x = pick(i)
  show("kw size") { fwd_kw(x, :size) }
  show("kw max") { fwd_kw(x, :max) }
  show("kw max 2") { fwd_kw(x, :max, 2) }
  show("kw max blk") { fwd_kw(x, :max) { |p, q| q <=> p } }
  show("kw max 2 blk") { fwd_kw(x, :max, 2) { |p, q| q <=> p } }
  show("kw min") { fwd_kw(x, :min) }
  show("kw min blk") { fwd_kw(x, :min) { |p, q| q <=> p } }
  show("kw first 2") { fwd_kw(x, :first, 2) }
  show("kw sort") { fwd_kw(x, :sort) }
  show("kw sort blk") { fwd_kw(x, :sort) { |p, q| q <=> p } }
  show("kw minmax") { fwd_kw(x, :minmax) }
  show("kw sum") { fwd_kw(x, :sum) }
  show("kw sum 10") { fwd_kw(x, :sum, 10) }
  show("kw sum blk") { fwd_kw(x, :sum) { |v| v * 2 } }
  show("kw count 2") { fwd_kw(x, :count, i == 2 ? "l" : 2) }
  show("kw upcase") { fwd_kw(x, :upcase) }
end

# ...and through a delegator's method_missing, the target boxed
class Fwd
  def initialize(o) = @o = o
  def method_missing(m, *a, **kw, &b) = @o.__send__(m, *a, **kw, &b)
  def respond_to_missing?(m, priv = false) = true
end
[Fwd.new([3, 1, 2]), Fwd.new(1..4)].each do |d|
  show("d size") { d.size }
  show("d max") { d.max }
  show("d max 2") { d.max(2) }
  show("d max blk") { d.max { |p, q| q <=> p } }
  show("d max 2 blk") { d.max(2) { |p, q| q <=> p } }
  show("d min 2") { d.min(2) }
  show("d first 2") { d.first(2) }
  show("d sort blk") { d.sort { |p, q| q <=> p } }
  show("d minmax") { d.minmax }
  show("d sum") { d.sum }
  show("d sum blk") { d.sum { |v| v * 2 } }
  show("d count 2") { d.count(2) }
  show("d count blk") { d.count { |v| v > 1 } }
  show("d select") { d.select { |v| v > 1 } }
  show("d map") { d.map { |v| v * 2 } }
end
show("d upcase") { Fwd.new("hello").upcase }
show("d count l") { Fwd.new("hello").count("l") }
