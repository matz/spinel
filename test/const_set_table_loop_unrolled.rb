# A class body's loop over a literal (or constant) table of literals whose
# block sets a constant named by the entry: one const_set per entry, each
# with its name a literal, as the loop over define_method names unrolls. The
# table stays the loop's value, and a name written in pieces is one literal.
module Nodes
  class Unary
    attr_reader :x
    def initialize(x) = @x = x
  end
  %w{
    Limit
    Lock
  }.each do |name|
    const_set(name, Class.new(Unary))
  end
end
p Nodes::Limit.new(1).x
p Nodes::Lock.superclass
p Nodes::Lock.name

module Functions
  class Function
    def initialize(e) = @e = e
    def to_s = "#{self.class.name.split("::").last}(#{@e})"
  end
  KINDS = %i[Sum Max].freeze
  KINDS.each do |kind|
    const_set(kind, Class.new(Function))
  end
end
puts Functions::Sum.new(1), Functions::Max.new(2)
p Functions::KINDS

module Errors
  %w[Parse Load].each do |n|
    const_set("#{n}Error", Class.new(StandardError))
  end
end
begin
  raise Errors::LoadError, "boom"
rescue StandardError => e
  p e.class, e.message
end
p Errors::ParseError.ancestors.include?(StandardError)

class Codes
  { Red: 31, Green: 32 }.each do |name, code|
    const_set(name, code)
  end
end
p Codes::Red, Codes::Green

# a repeated key: the Hash holds it once, where it was first written, with its
# last value, and the loop runs once for it, in that place
class Shades
  { Red: 31, Red: 32, Blue: 34 }.each do |name, code|
    puts "#{name} #{code}"
    const_set(name, code)
  end
end
p Shades::Red, Shades::Blue
class Tints
  { Red: 31, Blue: 34, Red: 32 }.each do |name, code|
    puts "#{name} #{code}"
    const_set(name, code)
  end
end
p Tints::Red, Tints::Blue
