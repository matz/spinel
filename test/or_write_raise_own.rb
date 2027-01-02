# A raise that is not Kernel's gives a value, which `||=` writes: one method_missing answers...
class Quiet
  undef_method :raise
  def method_missing(name, *args) = "#{name} #{args.size}"
  def respond_to_missing?(*) = true
  def go = (@v ||= raise("q"); @v)
  def at(h) = (h[1] ||= raise("q"); h)
end
p Quiet.new.go
p Quiet.new.at({})
class Bare < BasicObject
  def method_missing(name, *args) = "bare #{name}"
  def go = (@v ||= raise("q"); @v)
end
p Bare.new.go

# ...and one the self of an instance_eval block defines
class Room
  def initialize = @exits = {}
  def exit(d) = "door #{d}"
  def at(&b) = (instance_eval(&b); self)
  attr_reader :exits
end
p Room.new.at { @exits[:n] ||= exit(:n) }.exits

# ...and a Struct's member
h = {}
Struct.new(:abort).new(3).instance_eval { h[1] ||= abort }
p h
