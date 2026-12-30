# A find or count the program gives Enumerator takes the splat itself.
class Enumerator
  def find(*a) = [:mine, a.size, block_given?]
  def count(*a) = [:own, a]
end
def f(e, *a, &b) = e.find(*a, &b)
def c(e, *a, &b) = e.count(*a, &b)
p f([1].each) { 1 }
p f([1].each, 1, 2, 3) { 1 }
p c([1].each, 1, 2, 3)
x = [1, 2]
p [1].each.find(*x)
