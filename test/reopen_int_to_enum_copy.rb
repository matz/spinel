# to_enum(:m) on self in a program's own Integer method, which call
# sites take as a copy with self as its first parameter: the Enumerator
# runs the method. A Float method is covered beside it.
class Integer
  def downs
    return to_enum(:downs) unless block_given?
    i = self
    while i > 0
      yield i
      i -= 1
    end
  end
  def steps(by)
    return to_enum(:steps, by) unless block_given?
    yield self
    yield self + by
  end
  # a builtin's name: Integer#times runs, as in CRuby
  def ticks = to_enum(:times)
end
p 3.downs.to_a, 3.downs.class
e = 2.downs
p e.next, e.next
p 3.downs { |x| x }
p 5.steps(10).to_a, 5.steps(10).map { |x| x * 2 }
n = 4
p n.downs.select(&:even?)
p 3.ticks.to_a, n.ticks.map { |x| x * 2 }
class Float
  def halves
    return to_enum(:halves) unless block_given?
    yield self / 2
    yield self / 4
  end
end
p 2.0.halves.to_a
x = 8.0
p x.halves.map { |v| v + 1 }
