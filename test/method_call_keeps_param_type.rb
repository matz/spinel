# A method reached through its Method takes the values that call passes:
# the written calls of it, which pass Integers, do not narrow its parameter.
class Ctx
  def initialize = @h = {}
  def [](k) = @h[k]
  def []=(k, v)
    @h[k] = v
  end
end

class Agg
  def initialize(&blk) = @blk = blk
  def feed(ctx, v) = @blk.call(ctx, v)
end

a = Agg.new do |fn, value|
  next if value.nil?
  fn[:max] = value if fn[:max].nil? || value > fn[:max]
end
ctx = Ctx.new
[1.5, nil, 2.5].each { |v| a.method(:feed).call(ctx, v) }
p ctx[:max]
h = {}
[3, 4].each { |v| a.feed(h, v) }
p h

b = Agg.new { |fn, value| fn[:last] = value }
g = {}
[0.5, nil, 1.25].each { |v| b.method(:feed).call(g, v) }
p g
[7].each { |v| b.feed(g, v) }
p g
