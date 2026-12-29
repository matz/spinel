# A Lazy held in a variable is an Enumerator to ===, case/when, in, grep and
# the comparisons of its class, whichever way the class is named.
z = [1, 2].lazy
En = Enumerator
Lz = Enumerator::Lazy
k = [Enumerator, Integer][0]
l = [Enumerator::Lazy, 1][0]
b = [z, 1][0]
p [Enumerator === z, En === z, k === z, l === z]
p [Enumerator === b, En === b, k === b, l === b]
p [z.is_a?(Enumerator), z.is_a?(En), z.is_a?(k), z.kind_of?(k), z.is_a?(l)]
p [b.is_a?(Enumerator), b.is_a?(En), b.is_a?(k), b.is_a?(l)]
p [z.instance_of?(Enumerator), b.instance_of?(k), z.instance_of?(l)]
def name(x)
  case x
  when Integer then "Integer"
  when Enumerator then "Enumerator"
  else "other"
  end
end
p [name(z), name(1), name([1].each), name("a"), name(nil)]
p (case z when En then 1 else 2 end)
p (case z when Enumerator then 1 else 2 end)
p (case z when Integer then 1 when k then 2 else 3 end)
p (case b when En then 1 else 2 end)
p (z in Enumerator)
p (b in Enumerator)
p (z in Integer)
p [z, 1, [2].each].grep(Enumerator).size
p [z, 1, [2].each].grep(Enumerator::Lazy).size
p [z, 1].any?(Enumerator), [1, 2].any?(Enumerator)
p Enumerator::Lazy < Enumerator, Enumerator::Lazy <= En, Enumerator > Enumerator::Lazy
p Enumerator < Enumerator::Lazy, Enumerator::Lazy <=> Enumerator, Enumerator::Lazy < Integer
p Enumerator::Lazy.superclass, z.class.superclass, k.superclass
p Enumerator::Lazy.ancestors.take(3), z.class.ancestors.include?(Enumerator)
p [Enumerable === z, Object === z, Comparable === z, Integer === z]
# an Enumerator is no Lazy
e = [1].each
p [l === e, Enumerator === e, En === e, e.is_a?(l), (e in Enumerator::Lazy)]
p z.map { |x| x * 2 }.first(1), z.map { |x| x + 1 }.to_a
