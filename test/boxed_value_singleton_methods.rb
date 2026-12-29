# singleton_methods on a value of several kinds: a builtin value has none, and an object of a class under a builtin, of an
# exception or of a native class lists its own, whatever the class is below
require "set"
class Plain; end
class Items < Array; end
class Table < Hash; end
class Oops < StandardError; end
class Blank < BasicObject; end
module Extra
  def extra = 1
end
one = Plain.new
def one.only = 1
items = Items.new
def items.first_of = 2
table = Table.new
table.extend(Extra)
p one.only, items.first_of, table.extra

values = [nil, true, 3, 2**70, 1.5, :a, "s", [1], { a: 1 }, 1..2, /a/, proc { 1 }, 1.method(:+), Time.at(0), [1].each,
          Rational(1, 2), Complex(1, 2), $stdout, Object.new, Set.new([1]), StandardError.new("e"), Oops.new("o"),
          Plain.new, one, Items.new, items, Table.new, table]
values.each { |v| puts "#{v.class} #{v.singleton_methods} #{v.singleton_methods(false)}" }

# with no class of the program among them
[nil, "s", [1]].each { |v| p v.singleton_methods }

# an object without Kernel has no such method
[Blank.new, 1].each do |v|
  p v.singleton_methods
rescue NoMethodError
  puts "NoMethodError"
end
