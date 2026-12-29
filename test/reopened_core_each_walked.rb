# Range#each and Hash#each reopened by the program: the methods those classes
# have from Enumerable walk what it yields, on a value of the class, on one of
# a subclass, and on one known only at run time. A method of the class's own
# (Hash#select, Range#sum of Integers) does not.
class Range
  def each
    yield 41
    yield 7
    self
  end
end
class Hash
  def each
    yield [:z, 1]
    self
  end
end
class Span < Range
  def twice
    n = 0
    each { |x| n += x; yield x }
    n
  end
end
class Opts < Hash; end
class Step < Range
  def each
    yield 3
    yield 9
    self
  end
end

def range_forms(s)
  p s.to_a, s.entries, s.first(1), s.first, s.sum, s.sum(0), s.sum { |x| x }
  p s.min, s.max, s.minmax, s.min(1), s.count, s.count(41), s.count { |x| x > 8 }
  p s.min { |a, b| b <=> a }, s.last(1), [*s], [0, *s], Array(s)
  p s.sort, s.map { |x| x + 1 }, s.min_by { |x| x }, s.each_with_index.to_a
  p s.group_by { |x| x.odd? }, s.inject { |a, b| a - b }
end
range_forms(Span.new(1, 3))
s = Step.new(1, 3)
p s.to_a, s.first(1), s.sum, s.minmax, s.min(1), s.count(9), s.count { |x| x > 8 }, s.last(1), [*s]
p Span.new(1, 3).twice { |x| p x }

r = (1..3)
p r.min(1), r.last(1), [*r], Array(r), r.to_a, r.sum
a, b = *r
p a, b
x = []
for q in r do x << q end
p x
case 41
when *r then puts "in"
end
p ("a".."c").to_a, ("a".."c").map { |v| v }, ("a".."c").count, [*"a".."c"]

def hash_forms(h)
  p h.count, h.sort, h.entries, h.map { |k, v| [k, v] }, h.first, h.first(1), h.max
  p h.sort_by { |k, v| v }, h.min_by { |k, v| v }, h.each_slice(1).to_a, h.each_with_index.to_a
  p h.reduce(0) { |n, (k, v)| n + v }, h.sum { |k, v| v }, h.zip([1]), h.to_set.size
  p h.to_a, h.select { |k, v| v > 1 }, h.reject { |k, v| v > 1 }, h.any? { |k, v| k == :z }
end
hash_forms({ a: 1, b: 2 })
o = Opts.new
o[:a] = 1
o[:b] = 2
p o.count, o.sort, o.map { |k, v| [k, v] }, o.min_by { |k, v| v }, o.each_with_index.to_a, o.to_a
p o.inject { |m, _| m }, o.group_by { |k, v| v }, o.flat_map { |k, v| [v] }

p [{ a: 1, b: 2 }, 5].map { |v| v == 5 ? 0 : [v.sort_by { |e| e }, v.each_slice(1).to_a, v.count] }
p [r, 5].map { |v| v == 5 ? 0 : [v.sort_by { |e| e }, v.each_slice(1).to_a, v.entries] }
