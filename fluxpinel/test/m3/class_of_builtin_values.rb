# The class of a builtin value stays the builtin class, whatever the program
# does with the name after the first ask.
def values = [1, 1.5, :a, nil, [1], { a: 1 }, +"s"]
def classes = values.map { |v| v.class.name }

first = values.map(&:class)
p classes, values.map { |v| v.is_a?(Comparable) }

# classes of the same names under a module
module Other
  class Integer; def who = :other; end
  class Hash; def who = :other; end
  class Array < ::Array; def who = :other; end
  class String < ::String; def who = :other; end
end
p classes, values.map { |v| v.respond_to?(:who) }
p Other::Array.new([1]).who, Other::String.new("s").who, Other::Hash.new.who
p Other::Array.new([1]).class, Other::String.new("s").class, [1].class, "s".class

# methods that the classes get after the first ask
class Integer; def who = :integer; end
class NilClass; def who = :nil; end
module Named; def named = self.class.name; end
class Symbol; include Named; end
class Hash; prepend Named; end
p 1.who, nil.who, :a.named, { a: 1 }.named, (2**70).who

# undef in a builtin class
class Float; undef_method :floor; end
begin
  1.5.floor
rescue NoMethodError => e
  puts e.message
end
p 1.5.ceil, 3.floor

# a value with a singleton class, beside one with none
one = [1, 2]
def one.who = :one
p one.who, [1, 2].respond_to?(:who), one.class

# the constant goes, and a class of the program takes the name
[:Array, :Hash, :Integer].each { |n| Object.send(:remove_const, n) }
class Array; def who = :mine; end
p [1].class.equal?(first[4]), [1].class.equal?(Array), Array.new.who, [1].respond_to?(:who)
p({ a: 1 }.class.equal?(first[5]), 1.class.equal?(first[0]), 1.who)
p classes
