# define_method of Kernel#method (or #public_method) as an UnboundMethod
# defines a method that captures the receiver's methods, as CRuby's does:
# in a class and in a module included into classes, of run-time names.
class Pt
  def initialize(x) = @x = x
  def x = @x
  def twice = @x * 2
  private def secret = 42
  define_method(:grab, Kernel.instance_method(:method))
end
module Grab
  define_method(:pgrab, Kernel.instance_method(:public_method))
end
class Name
  include Grab
  def initialize(s) = @s = s
  def size = @s.size
end
class Pt; include Grab; end

names = [:x, :twice]
names = names.reverse if ARGV.size > 3
names.each do |n|
  m = Pt.new(5).grab(n)
  p [m.name, m.call, m.receiver.x]
end
p Pt.new(7).pgrab(:twice).call
p Name.new("abcd").pgrab(:size).call
p Pt.new(1).grab(:secret).call
begin
  Pt.new(1).pgrab(:secret)
rescue NameError => e
  p e.class, e.name
end
p Pt.instance_method(:grab).arity, Grab.instance_method(:pgrab).arity
begin
  Pt.new(1).grab
rescue ArgumentError => e
  p e.message
end
