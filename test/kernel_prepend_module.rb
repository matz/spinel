# A module prepended to Kernel stands behind Object in every object's chain
module Negation
  def !; false; end
  def tag = [:tag, self.class]
  def add(x) = x + 1
  private def hidden = 3
end

module Kernel
  prepend Negation
end

def neg(v) = !v

class Own
  def !; :own; end
  def go = hidden
end

def choose(n)
  if n == 0
  end
end

p !choose(0) { |*| break 9 }, !choose(1)
p !nil, !3, !"a", neg(nil), neg(1), !Own.new
p nil.!, 4.!
if !nil then p 1 else p 2 end
p 3.tag, nil.tag, "s".add(4), tag, Own.new.tag, Own.new.go
p Object.ancestors, Own.ancestors, Own.new.respond_to?(:tag)
p Own.include?(Negation), Kernel.include?(Negation)
begin
  3.hidden
rescue NoMethodError => e
  puts e.message
end
