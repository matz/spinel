# obj.methods / public_methods / singleton_methods on a slot typed as a base
# class that holds an object of a subclass list that object's class, as CRuby
# does: the list was the base class's for every object the slot held.
class Sub
  def start = 0
end

class View < Sub
  def render = 1
end

class Ctl < Sub
  def process = 2
  def redirect = 3
  protected def guarded = 4
end

class Deep < Ctl
  def deep = 5
end

#: (Integer) -> Sub
def pick(n)
  case n
  when 0 then Sub.new
  when 1 then View.new
  when 2 then Ctl.new
  else Deep.new
  end
end

class Holder
  # @rbs @it: Sub

  def initialize(it) = (@it = it)
  def own = @it.public_methods(false).sort
end

# self in a method a subclass inherits is the same: no declaration needed
class Base
  def a = 1
  def own = self.public_methods(false).sort
  def has_b = self.methods.include?(:b)
end

class Kid < Base
  def b = 2
end

p Base.new.own, Kid.new.own
p Base.new.has_b, Kid.new.has_b

all = ARGV.empty?
4.times do |n|
  x = pick(n)
  p x.public_methods(false).sort
  p x.methods(false), x.singleton_methods
  p x.public_methods.include?(:redirect), x.methods.include?(:guarded)
  p x.public_methods.include?(:guarded), x.methods.include?(:deep)
  p x.public_methods(all).include?(:start)
  p Holder.new(x).own
end
