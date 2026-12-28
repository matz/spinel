# A method the program adds to a core class or module calls `p`, `format` or
# `rand` bare, and another core class of the program's defines that name:
# self's class is looked up first, Kernel's function answers for the others.
class Numeric
  def p(x) = "N#{x}"
  def format(f, *a) = "N#{f}#{a}"
  def rand = 9
end

class String
  def sprintf(*a) = "S#{a}"
end

module Comparable
  def bare = p(1)
  def nested = p(p(2))
  def in_block = [3, 4].map { |v| p(v) }
  def formatted = format("%03d", 5)
  def printed = sprintf("%x", 255)
  def with_default(y = p(6)) = y
end

puts 3.bare, 2.5.bare, Rational(1, 2).bare
puts "s".bare.inspect
puts :y.bare.inspect
puts 3.nested
puts "s".nested
puts 3.in_block.inspect
puts "s".in_block.inspect
puts 3.formatted, "s".formatted
puts 3.printed, "s".printed
puts 3.with_default
puts "s".with_default
puts [1, 2.5, "s", :y].map(&:bare).inspect

# a def on a class above: every self has it
class Integer
  def above = p(7)
  def nine = rand
  def two_given = p(8, 9)
end
puts 3.above, 3.nine
begin
  3.two_given
rescue ArgumentError => e
  puts e.message
end

# on classes below
class Array; def print(x) = "A#{x}"; end
class Hash; def print(x) = "H#{x}"; end
module Enumerable
  def shown = print(1)
end
puts [1].shown, { a: 1 }.shown
puts (1..2).shown.inspect

class Object
  def asked = p(10)
end
puts 3.asked
puts nil.asked.inspect
puts [].asked.inspect

class StandardError; def puts(x) = "E#{x}"; end
class Exception
  def said = puts("said")
end
puts StandardError.new.said
puts Exception.new.said.inspect

# Kernel's own reopening answers where no nearer class does
module Kernel; def warn(x) = "K#{x}"; end
class Integer; def warn(x) = "I#{x}"; end
module Comparable
  def warned = warn("w")
end
puts 3.warned, 3.5.warned, "s".warned

# an alias of a builtin method, an alias of a method of the program's, a
# define_method
class Numeric
  def doubled(x) = "D#{x}"
  alias select div
  alias_method :putc, :doubled
  define_method(:trap) { |x| "T#{x}" }
  def own_alias = select(2)
end
module Comparable
  def divided = select(2)
  def aliased = putc(3)
  def defined_so = trap(4)
end
puts 7.divided, 7.5.divided, 7.own_alias
puts 7.aliased
puts 7.defined_so
