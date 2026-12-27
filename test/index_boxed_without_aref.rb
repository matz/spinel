# `[]` with an Integer, a String or two arguments on a boxed value whose
# class has none is NoMethodError, an object and a class of the program included
class Box; end
def t
  yield
rescue => e
  "#{e.class}: #{e.message}"
end
n = ARGV.size
x = [Box.new, [1], 5, "ab", nil, :s, 1..2, 2.5, { a: 1 }, Box, true]
x.each { |v| p t { v[0] } }
x.each { |v| p t { v["a"] } }
x.each { |v| p t { v[0, 1] } }
x.each { |v| p t { v[0] = 1; :set } }

# those that have one, by their class, a method_missing or a Struct
St = Struct.new(:a)
Da = Data.define(:a)
class Own
  def self.[](i) = [:own, i]
end
class Below < Own; end
class Missing
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
[Own, Below, Array, Hash, Missing.new, St.new(3), Da.new(3), ->(y) { y }, 5.method(:+)].each { |v| p t { v[0] } }
[Comparable, Integer, $stdout, StandardError.new("e"), Time.at(0)].each { |v| p t { v[0] } }
