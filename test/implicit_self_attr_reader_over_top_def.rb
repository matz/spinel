# A class's own attr reader answers a receiverless call ahead of a top-level
# method of the name, also where the call has a splat or a block.
module Sized
  attr_reader :size
end

class Engine
  attr_accessor :size

  def via(*a) = size(*a)
  def blocked = size { 1 }
  def plain = size
end

class Sub < Engine
  def sub_via(*a) = size(*a)
end

class Box
  include Sized

  def initialize = @size = 8
  def via(*a) = size(*a)
end

# a method of the name with a rest parameter keeps the splat in the call
class Other
  def size(*r, **k) = 1
end

def size(...) = Engine.new.size(...)

Engine.new.size = 7

e = Sub.new
e.size = 3
p e.via, e.blocked, e.plain, e.sub_via, Box.new.via, Other.new.size
