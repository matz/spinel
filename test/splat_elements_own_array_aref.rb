# A splat hands on the Array's own elements, whatever `[]` the program gives Array.
class Array
  def [](*) = "34"
end

a = ["12"]
p Integer(*a)
p send(:Integer, *a)
p __send__(:Float, *a)
p send(:Rational, *a)
b = ["z", "36"]
p send(:Integer, b.first, **{ exception: false })
c = ["l", "L"]
p "hello".sub(*c)
d = [1, 2]
p "hello".slice(*d)
p a[0]
