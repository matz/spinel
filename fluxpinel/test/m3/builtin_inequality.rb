def different(a, b) = a != b
def comparisons
  [different("a", "b"), different(:a, :b), different(nil, 1),
   different([1], [2]), different(1.5, 2), different(1, 2)]
end

3.times { p comparisons }
classes = [String, Symbol, NilClass, Array, Float, Integer]
classes.each do |klass|
  klass.class_eval do
    alias_method :old_eq, :==
    define_method(:==) { |other| :equal }
  end
end
result = comparisons
classes.each { |klass| klass.alias_method :==, :old_eq }
p result, comparisons

a = [1]
def a.==(other) = nil
p different(a, a), different(a, [1])
def a.!=(other) = :different
p different(a, a)

def same(a, b) = [a == b, a != b, a === b]
[+"x", [1], {a: 1}].each do |value|
  def value.==(other) = :yes
  p same(1, value), same(1.5, value)
end
class TrueClass
  alias old_eq ==
  def ==(other) = other == 1 ? :yes : old_eq(other)
end
p same(1, true), same(2, true), same(1.0, true)
class TrueClass
  alias == old_eq
end
p same(1, true)

class String
  def ==(other) = true
end
class Symbol
  def ==(other) = true
end
p same("a", "b"), same(:a, :b)
