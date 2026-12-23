# Module subclasses: initialize, ivars, super, include/prepend, naming, Class.new(Module)
class TaggedModule < Module
  attr_reader :tag

  def initialize(tag)
    @tag = tag
    super() do
      define_method(:module_tag) { tag }
    end
  end

  def describe
    "TaggedModule:#{@tag}"
  end
end

m = TaggedModule.new("alpha")
p [m.class, m.is_a?(TaggedModule), m.is_a?(Module), m.is_a?(Class), m.tag, m.describe]
p m.name

class Host; end
Host.include(m)
p Host.new.module_tag

class SubTagged < TaggedModule
  def initialize(tag)
    super(tag + "-sub")
  end

  def describe
    "Sub(" + super + ")"
  end
end

sm = SubTagged.new("beta")
p [sm.class, sm.is_a?(SubTagged), sm.is_a?(TaggedModule), sm.is_a?(Module), sm.tag, sm.describe]

class SubHost; end
SubHost.include(sm)
p SubHost.new.module_tag

NAMED_TAGGED = TaggedModule.new("gamma")
p [NAMED_TAGGED.name, NAMED_TAGGED.tag]

anon_sub = Class.new(Module) do
  def label
    "anon-sub"
  end
end
am = anon_sub.new { def greet; "hi"; end }
p [am.is_a?(anon_sub), am.is_a?(Module), am.label]
class GreetHost; end
GreetHost.include(am)
p GreetHost.new.greet

begin
  TaggedModule.allocate
rescue NoMethodError => e
  puts "alloc: #{e.class}"
end

# Binding builtin module UnboundMethods via define_method
module AttrLike
  define_method(:respond_to_without_attrs?, Kernel.instance_method(:respond_to?))

  def respond_to?(name, include_all = false)
    return true if name == :virtual_attr
    respond_to_without_attrs?(name, include_all)
  end
end

class Record
  include AttrLike
  def real_attr; 1; end
end

rec = Record.new
p [rec.respond_to?(:real_attr), rec.respond_to?(:virtual_attr), rec.respond_to?(:missing)]
p [rec.respond_to_without_attrs?(:real_attr), rec.respond_to_without_attrs?(:virtual_attr)]

begin
  Class.new do
    define_method(:bad, String.instance_method(:upcase))
  end
rescue TypeError => e
  puts "bind_str: #{e.class}: #{e.message}"
end

# Endless and finite ObjRange#step and #%
t0 = Time.utc(2026, 1, 1, 0, 0, 0)
p (t0..).step(3600).take(3).map(&:hour)
p (t0..).step(3600).first(3).map(&:hour)
p ((t0..) % 3600).take(3).map(&:hour)
p (t0..(t0 + 7200)).step(3600).to_a.map(&:hour)

hours = []
(t0..(t0 + 7200)).step(3600) { |t| hours << t.hour }
p hours

begin
  (..t0).step(3600).take(1)
rescue ArgumentError => e
  puts "beginless_step: #{e.class}: #{e.message}"
end

# an instance of a Module subclass runs the hooks of its class, and dup keeps it one
class Hooks < Module
  attr_reader :seen
  def initialize(tag)
    super()
    @seen = [tag]
  end
  def included(base) = @seen << :included
  def extended(obj) = @seen << :extended
end
hm = Hooks.new(:h)
Class.new { include hm }
Object.new.extend(hm)
p hm.seen, hm.dup.class, hm.clone.class

# Module#initialize is private, and super in a module's own initialize is nil
module Plain
  def self.initialize = super
end
p Plain.initialize
begin
  Kernel.initialize
rescue NoMethodError => e
  puts e.message
end

# step walks toward the end only, as CRuby
Stepped = Struct.new(:v) do
  include Comparable
  def <=>(o) = v <=> o.v
  def succ = Stepped.new(v + 1)
  def +(n) = Stepped.new(v + n)
end
up = Stepped.new(1)..Stepped.new(7)
p up.step(-1).to_a, up.step(0).to_a, up.step(-2).first
p (Stepped.new(7)..Stepped.new(1)).step(-3).map(&:v)
p (Stepped.new(7)...Stepped.new(1)).step(-3).map(&:v), (Stepped.new(3)..Stepped.new(3)).step(-1).map(&:v)
begin
  (..Stepped.new(1)).step(2) { }
rescue ArgumentError => e
  puts e.message
end

# step and % with numeric ends are counted, and an Enumerator
def shown
  p(yield)
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end
shown { (1r..3r).step(1).size }
shown { (1r...3r).step(1).size }
shown { (1r..3r).step(1r / 2).size }
shown { [(1..3r).step(1).size, (1r..3).step(1).size, (1.0..3r).step(1).size] }
shown { [(2**64..2**64 + 6).step(2).size, (1..2**64).step(2**62).size] }
shown { e = (1r..3r).step(1); [e.with_index.size, e.each_slice(2).size, e.lazy.size] }
shown { e = (2**64..2**64 + 6) % 2; [e.is_a?(Enumerator), e.size, e.first(2), e.to_a.size] }
shown { [(1r..).step(1).size, (2**64..).step(1).size] }
shown { (2**64..2**64 + 6).step(1.5).to_a }
shown { [(1r..3r).step(-1).to_a, (3r..1r).step(-1).to_a] }
shown { (1r..3r).step(0) }
shown { (1r..3r).step(0) { } }
shown { (2**64..2**64 + 6) % 0 }

# a step longer than the Range of Times takes no addition past its end
t = Time.utc(2026, 1, 1)
shown { (t + 9..t).step(2**64).to_a }
shown { a = []; (t + 9..t).step(10**30) { a << _1 }; a }
shown { (t..t + 9).step(2**64).map(&:sec) }

# a Rational step whose count is no finite Integer
inf = Float::INFINITY
shown { (1r..inf).step(1).lazy.map { |x| x.to_i }.first(2) }
shown { [(1r..inf).step(1).find { |x| x > 3 }.to_i, (1r..-inf).step(-1).find { |x| x < -3 }.to_i] }
shown { (1r..10**400).step(0.5).find { |x| x > 2 } }
shown { (1r..3r).step(Float::NAN).to_a }
shown { [(1r..inf).step(1).size, (1r..-inf).step(-1).size, (1r..10**400).step(0.5).size] }

# a Float sum that rounds below a big begin does not start a walk
shown { [(2**64 + 7..3r).step(1.5).to_a, (2**64 + 1..3r).step(1.5).to_a, (2**53 + 1..3r).step(0.5).to_a] }
shown { a = []; (2**64 + 7..3r).step(1.5) { a << _1; break if a.size > 3 }; a }

# the pairs of an endless step have no size
shown { e = (1r..).step(1); [e.size, e.with_index.size, e.each_with_index.size] }
shown { e = (2**64..).step(1); [e.size, e.with_index.size, e.each_with_index.size] }

# first of a step whose exclusive end is behind the begin is nil
shown { [(2**64 + 5...2**64).step(1).first, (2**64...2**64 + 5).step(-1).first] }
shown { [(2**64 + 5...1).step(1).first, (2**64...Float::INFINITY).step(-1).first, (2**64...2.0**65).step(-1).first] }
shown { [(2**64...2**64).step(1).first, (2**64 + 5...2**64).step(-1).first] }

# a step that is not finite raises for Times, in either direction
shown { (t..t + 9).step(Float::NAN).to_a }
shown { (t + 9..t).step(Float::NAN).to_a }
shown { (t..t + 9).step(Float::INFINITY).to_a }
shown { (t + 9..t).step(Float::INFINITY).to_a }

# the step is compared exactly with the span of the Times
far = Time.at(2**53 + 1)
shown { (Time.at(0)..far).step(2**53 + 1).map(&:to_i) }
shown { [2**53, 2**53 + 1, 2**53 + 2].map { |n| (Time.at(0)..far).step(n).map(&:to_i).size } }
from = Time.at(5, 123456789, :nanosecond)
shown do
  [-1, 0, 1].map do |off|
    to = Time.at(15, 123456789 + off, :nanosecond)
    [(from..to).step(10).map(&:nsec), (to..from).step(-10).map(&:nsec), (from..to).step(Rational(10)).map(&:nsec), (from..to).step(10.0).map(&:nsec)]
  end
end

# an end one Float or Rational step after the begin keeps its last value
shown { [0.1, 0.7, 100.000000001, 1r / 3, 7r / 3, 1r / 3000000000, 0.000001].map { |s| (t..t + s).step(s).to_a.size } }
shown { s = 1r / 3000000000r; z = Time.at(0); (z..z + 2 * s).step(s).to_a.size }
shown { [0.1, 1.1, 1r / 3].map { |s| (from..from + s).step(s).to_a.size } }

# ends and steps below a nanosecond
half = Rational(1, 2_000_000_000)
zero = Time.at(0)
shown { [(zero..Time.at(half)).step(half).to_a.size, (zero...Time.at(half)).step(half).to_a.size, (Time.at(half)..zero).step(-half).to_a.size] }
shown { [(zero..Time.at(3 * half)).step(half).to_a.size, (from..from + half).step(half).to_a.size] }

# each_with_object over a stepped Range has its size, none for an endless one
shown { [(1r..3r).step(1), (2**64..2**64 + 6).step(2), (1r..).step(1), (2**64..).step(1)].map { _1.each_with_object([]).size } }
