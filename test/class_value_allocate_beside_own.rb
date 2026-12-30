# `k.allocate` on a class value in a program where one class has an `allocate` of its own: that one runs its
# method, every other class is allocated as Class#allocate does.

class Own
  def self.allocate = (o = super; o)
end
class Sch
  attr_accessor :x
end
class Sch2 < Sch
end
class W
  def initialize(k) = @k = k
  def wrap(klass)
    o = klass.allocate
    o.instance_variable_set(:@x, 3)
    o
  end
  def go = wrap(@k.class)
end
p W.new(Sch.new).go.class
p W.new(Sch2.new).go.x
p W.new(Own.new).wrap(Own.new.class).class
class Mk
  def self.make(k) = k.allocate
end
p [Sch, Sch2, Own].map { |k| Mk.make(k).class }
begin
  W.new(1).wrap(Comparable)
rescue NoMethodError => e
  puts e.class
end
begin
  W.new(1).wrap(Integer)
rescue TypeError, NoMethodError => e
  puts e.class
end

class Custom
  def self.allocate = :custom
end
[Sch.new, Custom.new].each { |obj| p Mk.make(obj.class).class }
