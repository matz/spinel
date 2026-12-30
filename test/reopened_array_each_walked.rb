# Array#each reopened by the program: the methods Array has from Enumerable
# walk what it yields, and its own (Array#any?, Array#find) its elements. So do
# those of another class, whatever Array a rewrite of the call goes through.
class Array
  def each
    yield 5
    yield 4
    self
  end
end
class Row < Array; end

def array_forms(a)
  p a.sort_by { |x| x }, a.each_slice(1).to_a, a.inject(:+), a.each_with_index.to_a, a.entries
  p a.each_with_index.map { |x, i| x * i }, a.each_cons(2).to_a, a.group_by { |x| x }
  p a.to_a, a.map { |x| x }, a.any? { |x| x > 3 }, a.count { |x| x > 3 }, a.find { |x| x > 1 }
  p a.find_index { |x| x > 1 }, a.take_while { |x| x < 3 }, a.sort, a.sum
end
array_forms([1, 2, 3])
t = Row.new([1, 2, 3])
p t.min_by { |x| x }, t.inject { |m, y| m * y }, t.partition { |y| y > 4 }, t.to_a

p [[1, 2, 3], 5].map { |v| v == 5 ? 0 : [v.sort_by { |e| e }, v.each_slice(1).to_a, v.entries] }
h = { a: 1, b: 2 }
p h.each_slice(1).to_a, h.each_cons(2).to_a, h.lazy.map { |x| x }.to_a, h.each_entry.to_a
p (1..3).each_with_index.to_a, (1..3).each_slice(2).to_a
