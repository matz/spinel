# define_singleton_method with a class method of another class, as a Method or
# an UnboundMethod: the class takes the method where it is under the class
# that owns it, and the call raises TypeError where it is not.
class Base
  STEP = 4
  def self.up = "up:#{name}"
  def self.add(a, b = 2, *r, k: 0, &bl) = [self, a, b, r, k, bl ? bl.call(a) : nil]
  def self.step = STEP
  class << self
    def in_sclass(x) = [x, self]
  end
end

class Mid < Base; end

class Low < Mid
  def self.up = "low:#{name}"
end

class InBody < Base
  RESULT = define_singleton_method(:up2, Base.method(:up).unbind)
  self.define_singleton_method(:add2, method(:add))
end

module Helper
  def self.hi(a = 1) = [self, a]
end

class Other
  def self.uu = 1
end

p Low.respond_to?(:add2)
r = Low.define_singleton_method(:add2, Base.method(:add).unbind)
p r, Low.respond_to?(:add2), Base.respond_to?(:add2)
p Low.add2(1), Low.add2(1, 5, 6, k: 3) { |q| q + 1 }
begin
  Low.add2
rescue ArgumentError => e
  puts e.message
end

p Low.define_singleton_method(:step2, Mid.method(:step))
p Low.step2

p Low.up
Low.define_singleton_method(:up, Base.method(:up).unbind)
p Low.up, Mid.up

name = :sc
um = Base.method("in_sclass").unbind
Low.define_singleton_method(name, um)
p Low.sc(3), name

p Base.respond_to?(:own)
Base.define_singleton_method(:own, Base.method(:up))
p Base.own, Mid.own

[:up, :step].each { |n| Other.singleton_methods.include?(n) || p(n) }
[:e1, :e2].each { |n| Mid.define_singleton_method(n, Base.method(:up).unbind) }
p Mid.e1, Mid.e2

p InBody::RESULT, InBody.up2, InBody.add2(7)

Helper.define_singleton_method(:hey, Helper.method(:hi))
p Helper.hey(4)

def try
  p yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
try { Low.define_singleton_method(:x, Helper.method(:hi).unbind) }
try { Low.define_singleton_method(:x, Other.method(:uu).unbind) }
try { Low.define_singleton_method(:x, Other.method(:uu)) }
try { Base.define_singleton_method(:x, Low.method(:up)) }
p((Helper.define_singleton_method(:x, Base.method(:step)) rescue $!.class))
p Low.respond_to?(:x)

# a super in the method runs above the class that has the method, __method__
# gives the first name, and the class may be frozen after the call
class Upper
  def self.src(a = 0) = [:upper, name, a]
end

class Lower < Upper
  def self.src(a = 1) = [:lower, super(a)]
  def self.mine = __method__
end

class Lowest < Lower
end

text = "x".dup
text.freeze
Lower.define_singleton_method(:tag, Lower.method(:src).unbind)
p Lower.tag, Lowest.tag(3)
Lowest.define_singleton_method(:named, Lower.method(:mine).unbind)
p Lowest.named
Lowest.freeze
p Lowest.frozen?, Lowest.named
