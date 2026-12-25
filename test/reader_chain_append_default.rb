class Person
  def initialize(n) = @name = n
  def name = @name
  def tag = name
end
pp = Person.new(String.new("ann"))
pp.tag << "!"
p pp.name
