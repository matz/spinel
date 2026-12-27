# A multiple assignment into a setter no method answers raises NoMethodError
# where it runs, after the right side.
class Dog; end
class Cat
  attr_writer :nope
  def inspect = "C"
end
class Exc < StandardError; end
def v(i) = (puts "rhs #{i}"; i)
def r(x) = (puts "recv"; x)
def t
  p yield
rescue NoMethodError => e
  puts e.message
end
t { Dog.new.nope, z = 1, 2 }
t { r(Dog.new).nope, z = v(1), v(2) }
t { z, Dog.new.nope = v(3), 4; z }
t { nil.nope, z = 1, 2 }
t { 5.label, z = 1, 2 }
t { 1.5.label, z = 1, 2 }
t { :s.label, z = 1, 2 }
t { true.label, z = 1, 2 }
t { "s".label, z = 1, 2 }
t { (2**70).label, z = 1, 2 }
t { Exc.new.nope, z = 1, 2 }
t { Cat.new.nope, z = 1, 2 }
a = 0
begin
  a, Dog.new.nope, b = 7, 8, 9
rescue NoMethodError => e
  puts e.message
end
p a, b
def m = (Dog.new.nope, z = 1, 2)
t { m }
begin
  x = nil
  x.nope, y = [1, 2]
rescue NoMethodError => e
  puts e.message
end
p y
class Dog; attr_reader :tail; end
t { Dog.new.tail, z = 1, 2 }
t { *Dog.new.nope = 1 }
t { x, *Dog.new.nope = 1, 2, 3 }
t { (Dog.new.nope, y), z = [1, 2], 3 }
t { for Dog.new.nope in [1]; end }
t { [1].nope, z = 1, 2 }
