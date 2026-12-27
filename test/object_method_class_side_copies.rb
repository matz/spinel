# ...from class sides, module methods, a class written ahead of the def, and beside a builtin module's method
def step(x) = (@s = (@s || 0) + x)
def tally2 = @t = (@t || 0) + 1
class En
  include Enumerable
  def each = yield(5)
  def go = 3
end
class Rg < Range
  def each = yield(1)
  def go = step(2)
end
class Rs < Rg
  def go2 = tally2
end
p En.new.go, step(4), tally2
p Rg.new(1, 9).go.to_a rescue p $!.class
p Rs.new(1, 2).go2
class Later
  include Comparable
  attr_reader :x
  KEYS = [:a, :b]
  def go = cnt(3)
  def self.cgo = cnt(4)
  class << self
    def sgo = cnt(5)
  end
  private def pgo = cnt(6)
  def run = pgo
end
LIST = %w[a b]
def cnt(x)
  @c = (@c || 0) + x
  tail(@c)
end
def tail(y) = [y, @c, self.is_a?(Module) ? name : self.class.name]
p cnt(1), Later.new.go, Later.cgo, Later.sgo, Later.new.run, Later.cgo, cnt(1)
class Sub < Later; end
p Sub.cgo, Sub.sgo, Later.cgo, Sub.new.go
p Later.singleton_methods.sort, Later.instance_methods(false).sort, Later.private_instance_methods(false)
class Body
  @c = 100
  V = cnt(1)
  W = [1, 2].map { |i| cnt(i) }
  def self.c = @c
end
p Body::V, Body::W, Body.c
module Mix
  def mgo = cnt(7)
  def self.sg = cnt(8)
end
class U1
  include Mix
end
class U2
  include Mix
  def initialize = @c = 50
end
p U1.new.mgo, U2.new.mgo, Mix.sg, Mix.sg
p Mix.instance_methods, Mix.singleton_methods
module Fn
  module_function
  def fgo = cnt(9)
end
p Fn.fgo, Fn.fgo
class Al
  def a = 1
  alias_method :b, :a
  alias c a
  undef_method :a
  def go = cnt(2)
end
p Al.new.go, Al.new.b
begin
  class Early
    def go = late(1)
  end
  Early.new.go
rescue NoMethodError => e
  p e.message
end
def late(x) = @l = x
p Early.new.go, late(3)
class Raises
  def self.go = bad
  def go = bad
end
def bad = @q ? 1 : raise("bad")
[-> { Raises.go }, -> { Raises.new.go }].each do |l|
  l.call
rescue => e
  p e.backtrace[0][/in .*/]
end
p defined?(cnt), defined?(@c), @c
