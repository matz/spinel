# Kernel's method answers for an object until the def of its own has run, and for a dup.
class A; end
o = A.new
p o.then { |x| 1 }
def o.then = 5
p o.then, o.dup.then { |x| 2 }
