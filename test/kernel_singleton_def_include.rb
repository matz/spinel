# A method defined on Kernel from outside leaves Kernel's functions to a blank slate that includes it.
def Kernel.twice(x) = x * 2

module Extra
  include Kernel
  def extra = block_given?
end

class Blank < BasicObject
  include ::Kernel
  def ask = block_given?
  def call = ask { 1 }
  def say = format("%03d", 7)
  def respond_to?(name, all = false) = name == :zip || super
end

class Hooked < BasicObject
  include ::Extra
  def method_missing(name, *args) = [name, args]
  def respond_to_missing?(*) = false
  def cls = self.class
end

b = Blank.new
p b.ask, b.call, b.say
p b.respond_to?(:zip), b.respond_to?(:dup), b.respond_to?(:nope)

h = Hooked.new
p h.extra, h.extra { 1 }, h.cls, h.zz(1), h.frozen?
p Kernel.twice(4)
