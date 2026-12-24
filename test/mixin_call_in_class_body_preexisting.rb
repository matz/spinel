module Hi; def hi = "hi"; end
class Dog; end
def talk(x) = (x.hi rescue "none")
class Runner
  puts talk(Dog.new)
end
class Dog; include Hi; end
puts talk(Dog.new)
