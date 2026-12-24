# Names a builtin answers on a boxed receiver as CRuby does: empty? and
# length where only size exists (an Enumerator, a MatchData), a builtin
# module compared with a class, an UnboundMethod's missing Method
# readers, and a Method's curry and composition
def nme
  p yield
rescue NoMethodError => e
  p e.message
end
[[1, 2].each, (1..3).each_slice(2), 1.step(5, 2), [1].each.with_index, "x".match(/x/), "s"].each do |v|
  nme { v.empty? }
end
[[7, 8].each, "abc", "x".match(/x/)].each { |v| nme { v.length } }
p Comparable < Object, Kernel < Object, Object < Kernel, Comparable > Object, Object > Comparable
p Kernel < BasicObject, BasicObject < Kernel, Comparable <=> Object, Kernel <=> Object
p Integer < Comparable, Comparable > Integer, Array < Enumerable, Enumerable < Array
k = [Comparable, Integer][rand(1)]
p k < Object, k <= Object
class Foo
  def hi(a) = a
end
um = Foo.instance_method(:hi)
nme { um.unbind }
nme { um.receiver }
u = [um, "s"][rand(1)]
nme { u.receiver }
nme { u.unbind }
nme { u << proc { 1 } }
nme { u >> proc { 1 } }
nme { u.curry }
def dbl(x) = x * 2
m = [method(:dbl), "s"][rand(1)]
p m.curry.call(4), m.curry.class
p (m >> proc { |y| y + 1 }).call(3), (m << proc { |y| y + 1 }).call(3)
pr = [proc { |y| y * 3 }, "s"][rand(1)]
p (pr << method(:dbl)).call(2), (pr >> method(:dbl)).call(2)
