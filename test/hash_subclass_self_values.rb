# self in a method of a Hash subclass holds values of any class: one read out
# of it there keeps its own class's methods.
class Page
  def initialize(n) = @n = n
  def length = "page #{@n}"
end

class Book < Hash
  def first_length = self[:a].length
  def lengths = values.map { |r| r.length }
end

b = Book.new
b[:a] = Page.new(1)
puts b.first_length
p b.lengths
