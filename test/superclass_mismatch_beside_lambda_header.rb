# a class header in a lambda beside one of another superclass: the first to run makes the class, the other raises

# called before the other header, and again after it
class A0; def who = "a"; end
class B0; def who = "b"; end
make0 = lambda { class Foo0 < A0; def x = 1; end }
p make0.()
begin
  class Foo0 < B0; def x = 2; end
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
make0.call
p Foo0.superclass, Foo0.new.x, Foo0.new.who
class Foo0; def y = 3; end
p Foo0.new.y

# called after it, through another local
class A1; end
B1 = Class.new
f1 = proc { class Foo1 < A1; end; 1 }
begin
  class Foo1 < B1; def z = 9; end
end
g = f1
2.times { begin; g.call; rescue TypeError => e; puts e.message; end }
p Foo1.superclass, Foo1.new.z

# never called
class A2; end
class B2; end
f2 = lambda { class Foo2 < A2; end }
begin
  class Foo2 < B2; def hi = 1; end
rescue TypeError => e
  puts e.message
end
p Foo2.superclass, Foo2.new.hi

# called after it, its error rescued
class A3; end
class B3; end
f3 = lambda { class Foo3 < A3; end; :made }
class Foo3 < B3; def hi = 1; end
begin
  p f3.call
rescue TypeError => e
  puts e.message
end
p Foo3.superclass, Foo3.new.hi
