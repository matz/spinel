# a call on self in an instance_eval or instance_exec block of an Array or
# Hash subclass's instance: an element read out of it keeps its own class's
# methods.
class Row
  def initialize(n) = @n = n
  def length = "row #{@n}"
end
class Stack < Array; end
class Book < Hash; end

s = Stack.new
s << Row.new(1)
p s.instance_eval { last.length }
p s.instance_exec(1) { |x| first(x).map(&:length) }
b = Book.new
b[:a] = Row.new(2)
p b.instance_exec(:a) { |k| fetch(k).length }
