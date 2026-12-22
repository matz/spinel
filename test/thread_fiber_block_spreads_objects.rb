# A Thread or Fiber block of several parameters takes the elements of a
# lone Array argument, and a method of an element's own class is found.
class Person
  def own = "own"
end

class Pet
  def own = "pet"
  def name = "Rex"
end

p Thread.new([Person.new, 1]) { |a, b| [a.own, b] }.value
p Thread.start([1, Person.new]) { |a, b| [a, b.own] }.value
p Thread.fork([Person.new, Pet.new]) { |a, b| [a.own, b.own, b.name] }.value
p Thread.new([Person.new]) { |a, b| [a.own, b] }.value
p Thread.new([Person.new, 1]) { |a, | a.own }.value

# an Array the program holds, and one a method returns
pair = [Pet.new, 2]
p Thread.new(pair) { |pet, n| "#{pet.name} #{n}" }.value
def pair_of(a, b) = [a, b]
p Thread.new(pair_of(Pet.new, Person.new)) { |a, b| a.name + b.own }.value

# a rest and an optional beside the first
p Thread.new([Person.new, Pet.new, Pet.new]) { |a, *r| [a.own, r.map { |x| x.name }] }.value
p Thread.new([Person.new, Pet.new]) { |a, b = nil| [a.own, b.name] }.value
p Thread.new([Person.new]) { |a, b = Pet.new| [a.own, b.name] }.value

p Thread.new(Person.new, Pet.new) { |a, *r| [a.own, r.first.name] }.value
p Thread.new([Person.new, Pet.new]) { |a, *r| r.last.name }.value
p Thread.new(Person.new, Pet.new) { |*r| r.last.name }.value
p Thread.new([Person.new, Pet.new]) { |*r| r[0][1].name }.value

# a lone parameter takes the Array whole, and two arguments are not spread
p Thread.new([Person.new, 1]) { |a| a.first.own }.value
p Thread.new([Pet.new], Person.new) { |a, b| [a.first.name, b.own] }.value
p Thread.new(Person.new) { |a, b| [a.own, b] }.value

p Fiber.new { |a, b| [a.own, b] }.resume([Person.new, 1])
p Fiber.new { |a, b| [a.own, b.name] }.resume([Person.new, Pet.new])
p Fiber.new { |a, *r| [a.own, r.first.name] }.resume([Person.new, Pet.new])
p Fiber.new { |a, b| [a.own, b.own] }.resume(Person.new, Pet.new)
p Fiber.new { |a, *r| [a.own, r.first.name] }.resume(Person.new, Pet.new)
p Fiber.new { |*r| r.last.name }.resume(Person.new, Pet.new)
p Fiber.new { |*r| r[0][1].name }.resume([Person.new, Pet.new])

# a later resume's value is what Fiber.yield answers
f = Fiber.new do |a, b|
  x, y = Fiber.yield(b)
  y.name + a.own + x.to_s
end
p f.resume([Person.new, 1]), f.resume([2, Pet.new])
