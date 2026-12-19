# A boxed receiver that holds a class: its `new` reaches the class's own
# self.new, which takes the call's arguments as a typed receiver's would.
class A
  def self.new(s) = "A:#{s}"
end
class B < A
  def self.new(*ps) = super(ps)
end
[A, B].each { |k| p k.new("x") }
[A, B].each { |k| p k.new(1) }

class Pattern
  def self.new(string, **options) = "P:#{string}:#{options}"
end
class Composite < Pattern
  def self.new(*patterns, **options)
    case patterns.size
    when 1 then patterns.first
    else super(patterns, **options)
    end
  end
end
module Reg
  def self.[](name)
    return name if name.respond_to? :new
  end
  def self.new(*input, type: nil, **options)
    input = input.first if input.size < 2
    case input
    when String then self[type].new(input, **options)
    end
  end
end
p Reg.new("a", type: Pattern)
p Reg.new("b", type: Composite)
p Reg.new("c", type: Pattern, k: 1)
