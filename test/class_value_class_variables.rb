# Module#class_variables on a Class value held in a boxed slot or a typed
# Class local: the names the class and its ancestors hold, [] for none.
class C
  @@x = 5
end
class D < C
  @@y = 1
end
class E
end
module M
  @@z = 2
end
c = C
c = nil if ARGV.size > 99
p c.class_variables
d = [D, E][ARGV.size]
p d.class_variables
e = [E, 1][ARGV.size]
p e.class_variables
m = [M, nil][ARGV.size]
p m.class_variables
def f(k) = k.class_variables
p f(C)
f(nil) if ARGV.size > 99
