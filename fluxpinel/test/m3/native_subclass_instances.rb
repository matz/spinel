# program subclasses of Monitor, OpenStruct and Enumerator

require "monitor"
require "ostruct"

class M < Monitor
  def twice(&blk) = synchronize { synchronize(&blk) }
end
m = M.new
p m.synchronize { :msub }, m.twice { :nested }, m.class, m.is_a?(Monitor)
p m.mon_locked?, m.try_enter, m.mon_owned?, m.exit
c = m.new_cond
p c.class
class M2 < Monitor
  def initialize(tag)
    super()
    @tag = tag
  end
  attr_reader :tag
end
m2 = M2.new(:t)
p m2.tag, m2.synchronize { m2.tag }, m2.instance_variables

class OS < OpenStruct
  def shout = a.to_s.upcase
end
o = OS.new(a: 1, b: "two")
p o.a, o.b, o[:a], o.to_h, o.respond_to?(:a), o.respond_to?(:zz), o.class, o.shout
o.c = 3
o[:d] = 4
p o.c, o.d, o.dig(:b), o.each_pair.to_a
p o.each_pair { }.equal?(o)
p o.inspect, o.to_s
p o == OS.new(a: 1, b: "two", c: 3, d: 4), o.delete_field(:c), o.c
p o.is_a?(OpenStruct)
class OS2 < OpenStruct
  def initialize(h = {}, extra: 1)
    super(h)
    self.extra = extra
  end
end
p OS2.new({ x: 1 }, extra: 5).to_h

class E2 < Enumerator; end
e = E2.new { |y| y << 1 << 2 << 3 }
p e.map { |x| x * 3 }, e.to_a, e.next, e.next, e.class, e.is_a?(Enumerator), e.include?(2)
p e.each_slice(2).to_a, e.with_index.to_a, e.first(2), e.size
class E3 < Enumerator
  def initialize(n)
    super() { |y| n.times { |i| y << i } }
  end
end
p E3.new(3).to_a, E3.new(2).map { |x| x + 1 }
# a copy, a frozen object, hash keys and == go by what the OpenStruct holds
require "ostruct"
class Opts < OpenStruct; end
o = Opts.new(a: 1)
d = o.dup
d.a = 2
c = o.clone
c[:b] = 3
p o.a, d.a, d.class, o.to_h, c.to_h
p o == OpenStruct.new(a: 1), OpenStruct.new(a: 1) == o, o != Opts.new(a: 1), o.eql?(Opts.new(a: 1))
h = {o => 1}
p h[Opts.new(a: 1)], [o, Opts.new(a: 1)].uniq.size
f = Opts.new(a: 1).freeze
def e = (yield rescue $!.class)
p e { f.a = 2 }, e { f[:b] = 2 }, f.frozen?
p o, Opts.new
# an Enumerator copy has its own position, and a subclass's own each feeds Enumerable
class Three < Enumerator; end
e = Three.new { |y| y << 1; y << 2; y << 3 }
e2 = e.dup
p e.next, e.next, e2.next, e == e
class Tens < Enumerator
  def each
    yield 10
    yield 20
  end
end
t = Tens.new { |y| y << 1 }
p t.map { _1 }, t.to_a, t.first, t.include?(20), t.reduce(:+)
# each with a block of a generator returns what the generator's block did, and inspect names the subclass
class Gen < Enumerator; end
g = Gen.new { |y| y << 1; :done }
p g.each { }, g.inspect.start_with?("#<Gen: ")
