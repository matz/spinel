# A blockless Enumerable call on a Struct whose each the program writes: its Enumerator walks that each, and its size is
# the Struct's own, the count of its members. A proc handed on as the block walks the each too.
class W < Struct.new(:a, :b)
  def each
    return to_enum(:each) unless block_given?
    yield 7; yield 8; yield 9
    self
  end
end
def b(x) = [x, 1][0]
def sizes(x)
  p x.cycle(2).size, x.each_slice(2).size, x.each_cons(2).size, x.each_with_index.size, x.map.size, x.group_by.size, x.each_entry.size
  p x.each_slice(2), x.each_with_index, x.map, x.each_cons(2)
end
def walks(x)
  p x.each_slice(2).to_a, x.each_cons(2).to_a, x.each_with_index.to_a, x.each_entry.to_a, x.reverse_each.to_a, x.cycle.first(4)
  p x.map.with_index { |v, i| [i, v] }, x.each_slice(2).map { |v| v.size }, x.each_with_index.next, x.first(2), x.entries
end
def procs(x, by, odd)
  p x.map(&by), x.sort_by(&by), x.reject(&odd), x.select(&odd), x.filter(&odd), x.find_all(&odd), x.min_by(&by), x.sum(&by)
end
w = W.new(1, 2)
by = ->(v) { -v }
odd = :odd?.to_proc
[w, b(w)].each { |x| sizes(x); walks(x); procs(x, by, odd) }
sizes(b(w)); walks(b(w)); procs(b(w), by, odd)
p w.cycle(2).size, w.each_slice(2).size, w.each_with_index.size, w.map(&by), w.sort_by(&by), w.select(&odd)
p b(w).cycle(2).size, b(w).each_slice(2).size, b(w).each_slice(2).to_a, b(w).map(&by), b(w).select(&odd)
p b(w).size, b(w).length, b(w).values, b(w).to_a, b(w).values_at(0, 1)
