# A rescue modifier whose expression answers an object of a subclass and
# whose rescue value is a sibling: the result holds the expression's object.
class Pet
  def initialize(n) = @n = n
  def name = "pet#{@n}"
end
class Dog < Pet
  def name = "dog#{@n}"
end
class Cat < Pet
  def name = "cat#{@n}"
end
def pick(i) = i.odd? ? Dog.new(i) : Cat.new(i)
y = pick(1)
puts y.name
dogs = [Dog.new(5)]
z = dogs.first rescue Cat.new(6)
puts z.name
