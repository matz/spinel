# An attribute or a Struct member named after a method every object has (then, tap, display, to_enum, extend) is
# what a call of the name answers, on a boxed receiver too.
class If1
  attr_reader :cond, :then, :else
  def initialize(c, t, e) = (@cond, @then, @else = c, t, e)
  def run = cond ? self.then : self.else
  def both = [@then, self.else].map { |x| x.is_a?(If1) ? x.then : x }
end
i = If1.new(true, 1, If1.new(false, 2, "e"))
p i.run, i.both, i.else.then, i.then { 3 }
p 5.then { |x| x + 1 }, [i, 7].map { |x| x.is_a?(If1) ? x.then : x.then { |y| y * 2 } }
N1 = Struct.new(:then, :display, keyword_init: true)
n = N1.new(then: 4, display: "none")
p n.then, n.display, n, n.to_h, n[:then], n == n.dup
n.then = 9
n[:display] = "x"
p n.then, n.display, n.members
class St1 < Struct.new(:display, :tap); def show = "#{display}/#{tap}"; end
p St1.new("b", 2).show, St1.new(1, 3).tap
puts 3.then.next + 1
D1 = Data.define(:then, :extend)
d = D1.new(then: 1, extend: "ex")
p d.then, d.extend, d.with(then: 5).then, d
class K2
  attr_reader :name, :class_name, :send, :hash, :display, :object_id, :freeze, :then, :tap, :dup, :instance_of
  def initialize = (@name = 1; @send = 2; @hash = 3; @display = 4; @object_id = 5; @freeze = 6; @then = 7; @tap = 8; @dup = 9)
end
k = K2.new
p k.name, k.send, k.hash, k.display, k.object_id, k.freeze, k.then, k.tap, k.dup
xs = [k, "s"]
p xs[0].display, xs[0].then, xs[0].dup, xs[0].send, xs[0].hash
S3 = Struct.new(:then, :b)
s = S3.new(1, 2)
p s.then
xs = [s, 3]
p xs[0].then
S4 = Struct.new(:tap, :b)
s = S4.new(1, 2)
p s.tap
xs = [s, 3]
p xs[0].tap
S5 = Struct.new(:display, :b)
s = S5.new(1, 2)
p s.display
xs = [s, 3]
p xs[0].display
S6 = Struct.new(:to_enum, :b)
s = S6.new(1, 2)
p s.to_enum
xs = [s, 3]
p xs[0].to_enum
S7 = Struct.new(:extend, :b)
s = S7.new(1, 2)
p s.extend
xs = [s, 3]
p xs[0].extend
S8 = Struct.new(:singleton_class, :b)
s = S8.new(1, 2)
p s.singleton_class
xs = [s, 3]
p xs[0].singleton_class
S9 = Struct.new(:define_singleton_method, :b)
s = S9.new(1, 2)
p s.define_singleton_method
xs = [s, 3]
p xs[0].define_singleton_method
class K10
  attr_accessor :display, :to_enum
  def initialize = @display = @to_enum = 1
end
xs = [K10.new, 1]
x = xs[0]
p x.display
p x.to_enum
class K11
  attr_accessor :tap
  def initialize = @tap = 1
end
k = K11.new
p k.tap
Sq = Struct.new(:to_h, :b)
s = Sq.new([:q], 2)
xs = [s, {a: 1}]
p xs[0].to_h, xs[1].to_h, s.to_h
Tq = Struct.new(:to_s, :inspect)
t = Tq.new("tt", "ii")
ys = [t, 1]
p ys[0].to_s, ys[0].inspect, t
puts t, "#{t}", ys[0].to_s
Uq = Struct.new(:itself, :each_entry)
u = [Uq.new(3, 4), 1]
p u[0].itself, u[0].each_entry, u[1].itself
