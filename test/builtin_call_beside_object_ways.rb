# each way an object of a program's class comes to be, read out of an Array
# beside a String: a builtin's name called on it is the object's own method
require "set"
require "singleton"

class K
  attr_accessor :v
  def initialize(v = 0) = @v = v
  def strip = [:own, self.class.name]
  def again = self.class.new(1)
  def coerce(o) = [K.new(o), self]
  def +(o) = K.new(1)
  define_method(:mk) { K.new(1) }
  def self.build(v) = new(v)
  def self.build_self(v) = self.new(v)
  class << self
    alias make new
  end
end
class Sub < K; end
class Below < K
  def self.new(v) = super
end
Made = Class.new(K)
Body = Class.new do
  def strip = :body
end
class Err < StandardError
  def strip = :err
end
St = Struct.new(:v) do
  def strip = :struct
end
Da = Data.define(:v) do
  def strip = :data
end
class Ary < Array
  def strip = :ary
end
class Str < String
  def strip = :str
end
class One
  include Singleton
  def strip = :one
end
class Any
  def method_missing(name, *) = name == :foo ? K.new(1) : super
  def respond_to_missing?(*) = true
end
class Holder
  @@c = K.new(1)
  def self.c = @@c
  def initialize = @x = K.new(1)
end
class Ord < K
  include Comparable
  def <=>(o) = v <=> o.v
  def succ = Ord.new(v + 1)
end
class Plain < Array; end
def give = yield(K.new(1))
def rescued
  raise Err, "m"
rescue => e
  e
end
def caused
  begin
    raise Err
  rescue
    raise "outer"
  end
rescue => e
  e.cause
end
def errinfo
  raise Err
rescue
  $!
end
CONST = K.new(1)
$g = K.new(1)
n = ARGV.size
local = Class.new(K) { def strip = :local }
q = Queue.new
q << K.new(1)

p [K.new(1), " s "][n].strip
p [K.allocate, " s "][n].strip
p [K.new(1).dup, " s "][n].strip
p [K.new(1).clone(freeze: false), " s "][n].strip
p [Marshal.load(Marshal.dump(K.new(1))), " s "][n].strip
p [K.method(:new).call(1), " s "][n].strip
p [[1].map(&K.method(:new))[0], " s "][n].strip
p [K.send(:new, 1), " s "][n].strip
p [Made.new(1), " s "][n].strip
p [local.new(1), " s "][n].strip
p [Body.new, " s "][n].strip
p [Object.const_get(%w[K Sub][n]).new(1), " s "][n].strip
p [[K, Sub][n].new(1), " s "][n].strip
p [K.build(1), " s "][n].strip
p [Sub.build_self(1), " s "][n].strip
p [K.make(1), " s "][n].strip
p [Below.new(1), " s "][n].strip
p [K.new(0).again, " s "][n].strip
p [K.instance_exec(1) { |v| new(v) }, " s "][n].strip
p [K.class_eval { new(1) }, " s "][n].strip
p [Hash.new { |h, k| h[k] = K.new(k) }[1], " s "][n].strip
p [Array.new(1) { K.new(1) }.first, " s "][n].strip
p [Array.new(2, K.new(1)).last, " s "][n].strip
p [Enumerator.new { |y| y << K.new(1) }.next, " s "][n].strip
p [Thread.new { K.new(1) }.value, " s "][n].strip
p [Fiber.new { K.new(1) }.resume, " s "][n].strip
p [q.pop, " s "][n].strip
p [catch(:t) { throw :t, K.new(1) }, " s "][n].strip
p [Holder.new.instance_variable_get(:@x), " s "][n].strip
p [Holder.c, " s "][n].strip
p [CONST, " s "][n].strip
p [$g, " s "][n].strip
p [1.then { |v| K.new(v) }, " s "][n].strip
p [[1].inject(nil) { |_, v| K.new(v) }, " s "][n].strip
p [give { |x| x }, " s "][n].strip
p [->(a, b) { K.new(b) }.curry[0][1], " s "][n].strip
p [Any.new.foo, " s "][n].strip
p [K.new(0).mk, " s "][n].strip
p [3 + K.new(1), " s "][n].strip
p [rescued, " s "][n].strip
p [caused, " s "][n].strip
p [errinfo, " s "][n].strip
p [Err.exception("x"), " s "][n].strip
p [St.new(1), " s "][n].strip
p [St[1], " s "][n].strip
p [Da.new(v: 0).with(v: 1), " s "][n].strip
p [Ary.new, " s "][n].strip
p [Str.new("x"), " s "][n].strip
p [One.instance, " s "][n].strip
p [[Ord.new(2), Ord.new(1)].min, " s "][n].strip
p [Ord.new(1).clamp(Ord.new(1), Ord.new(3)), " s "][n].strip
p [(Ord.new(1)..Ord.new(2)).to_a.last, " s "][n].strip
p [Set[K.new(1)].first, " s "][n].strip
p [[K.new(1)].zip([2])[0][0], " s "][n].strip
p [(case [K.new(1), 2]; in [a, *] then a; end), " s "][n].strip
p [[K.new(1)].to_h { |x| [1, x] }.values[0], " s "][n].strip
p [Plain.new([K.new(1)])[0], " s "][n].strip
p [[[K.new(1)]].flatten[0], " s "][n].strip
