# self in a method of an Array subclass holds elements of any class: one read
# out of it there keeps its own class's methods.
class Row
  def initialize(n) = @n = n
  def length = "row #{@n}"
end

class Stack < Array
  def top_length = last.length
  def lengths = map { |r| r.length }
end

s = Stack.new
s << Row.new(1)
puts s.top_length
p s.lengths
