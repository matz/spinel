# A `next` or `break` value which a call without a type makes, in an arm
# that cannot run, is converted to the slot the block gives its value in.
class H
  attr_accessor :x
  def y = @x
end
o = H.new
o.x = "st"
a = [o]
def f = yield
p [1].map { next o.x.foo if o.x.respond_to?(:foo); 4 }
p [1].map { next o.y.foo if o.y.respond_to?(:foo); "s" }
p [1].map { next a[0].x.foo if a[0].x.respond_to?(:foo); 2.5 }
p [1].map { next o.x.foo if o.x.respond_to?(:foo); :s }
p [1].map { next o.x.foo if o.x.respond_to?(:foo); true }
p [1].map { next o.x.foo if o.x.respond_to?(:foo); [1] }
p [1].map { next o.x.foo if o.x.respond_to?(:foo); ["a"] }
p [1].map { next o.x.foo if o.x.respond_to?(:foo); {a: 1} }
p [1].map { next o.x.foo if o.x.respond_to?(:foo); o }.size
p [1].map { next o.x.foo + 1 if o.x.respond_to?(:foo); 4 }
p [1].map { if o.x.respond_to?(:foo) then next o.x.foo end; 4 }
p [1].map { next o.x.foo if o.x.respond_to?(:foo) && ARGV.empty?; 4 }
p [1].select { next o.x.foo if o.x.respond_to?(:foo); true }
p [1].find { next o.x.foo if o.x.respond_to?(:foo); true }
p [1].sort_by { next o.x.foo if o.x.respond_to?(:foo); 1 }
p [1].group_by { next o.x.foo if o.x.respond_to?(:foo); 1 }
p [1].inject(0) { |s, _| next o.x.foo if o.x.respond_to?(:foo); s + 1 }
p 2.times.map { next o.x.foo if o.x.respond_to?(:foo); 4 }
p [[1]].map { |r| r.map { next o.x.foo if o.x.respond_to?(:foo); 4 } }
p [1].map { begin; next o.x.foo if o.x.respond_to?(:foo); 4; ensure; end }
p(f { next o.x.foo if o.x.respond_to?(:foo); 4 } + 1)
p(loop do break o.x.foo if o.x.respond_to?(:foo); break 5 end)
p [1].each { break o.x.foo if o.x.respond_to?(:foo) }
i = 0
while i < 1
  i += 1
  next o.x.foo if o.x.respond_to?(:foo)
  p i
end
p [1].map { next o.x.abs if o.x.is_a?(Integer); 4 }
p [1].each_with_index { break o.x.foo if o.x.is_a?(Integer) }
def yf = p(yield)
yf { next o.x.foo if o.x.respond_to?(:foo); :s }
yf { next o.x.foo if o.x.respond_to?(:foo); nil }
yf { break o.x.foo if o.x.respond_to?(:foo); :t }
p [1].select { next o.x.foo if o.x.respond_to?(:foo); :s }
p [1].map { next o.x.foo if o.x.respond_to?(:foo); :u }
