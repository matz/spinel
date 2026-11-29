# A class body's loop over a literal (or constant) table of literals whose
# block sets a constant named by the entry: one const_set per entry, each
# with its name a literal, as the loop over define_method names unrolls. The
# table stays the loop's value, and a name written in pieces is one literal.
# An options object's `const_set`, a reader of an entry, is a method of the
# program's, not a constant write: the loops unroll beside it.
class Opts < Hash
  def const_set = self[:const_set]
end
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
# a class of the same last name in another module is another constant: the
# loop above still unrolls
module Other
  class Limit
    def self.where = "other"
  end
end
p Other::Limit.where
p Opts.new.const_set, Opts.new.tap { |o| o[:const_set] = 7 }.const_set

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

# a frozen Hash held by a constant is not the compile-time run's table (a
# Hash literal's is): the loop unrolls
class Levels
  TABLE = { Low: 1, High: 3 }.freeze
  TABLE.each { |name, level| const_set(name, level * 10) }
end
p Levels::Low, Levels::High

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
