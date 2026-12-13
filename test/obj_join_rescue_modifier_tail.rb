# The same as a method's whole body: the method answers the expression's
# object, not nil.
class Bird
  def initialize(n) = @n = n
  def name = "bird#{@n}"
end
class Owl < Bird
  def name = "owl#{@n}"
end
class Hen < Bird
  def name = "hen#{@n}"
end
def pick(i) = i.odd? ? Owl.new(i) : Hen.new(i)
y = pick(1)
puts y.name
owls = [Owl.new(5)]
def last_or(arr) = (arr.last rescue Hen.new(10))
puts last_or(owls).name
