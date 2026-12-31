# Which stages pack the values of `yield 1, 2` for next_values and each, and hand them apart to a later map.
class Two
  include Enumerable
  def each
    yield 1, 2
    yield 4, 5
  end
end
def src = Two.new.lazy
def show(n, l, m)
  puts "#{n}: #{l.next_values.inspect} #{m.map { |x, y| [y, x] }.to_a.inspect}"
end
show("none", src, src)
show("select", src.select { |x| x }, src.select { |x| x })
show("filter", src.filter { |x| x }, src.filter { |x| x })
show("find_all", src.find_all { |x| x }, src.find_all { |x| x })
show("reject", src.reject { |x| false }, src.reject { |x| false })
show("compact", src.compact, src.compact)
show("uniq", src.uniq, src.uniq)
show("uniq block", src.uniq { |x| x }, src.uniq { |x| x })
show("drop", src.drop(0), src.drop(0))
show("drop_while", src.drop_while { |x| false }, src.drop_while { |x| false })
show("take", src.take(1), src.take(1))
show("take_while", src.take_while { |x| true }, src.take_while { |x| true })
show("grep", src.grep(Array), src.grep(Array))
show("grep_v", src.grep_v(String), src.grep_v(String))
show("with_index", src.with_index, src.with_index)
show("with_index block", src.with_index { |x, i| }, src.with_index { |x, i| })
show("each_entry", src.each_entry, src.each_entry)
show("zip", src.zip([7, 8]), src.zip([7, 8]))
show("+", src + [3], src + [3])
show("reverse_each", src.reverse_each.lazy, src.reverse_each.lazy)
show("cycle", src.cycle.lazy, src.cycle(1).lazy)
def sizes(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
e = [].lazy
sizes("size 1") { e.cycle("bad").size }
sizes("size 2") { src.cycle("bad").size }
sizes("size 3") { e.cycle(2).size }
sizes("size 4") { e.cycle.size }
sizes("size 5") { [1].lazy.cycle(-1).size }
sizes("size 6") { src.cycle(2).size }
class Key
  def ==(_) = true
end
def ch(l, &b) = l.chunk(&b)
p ch([1, 2].lazy) { Key.new }.map { |_, xs| xs }.to_a

src.grep(Array).each { |*x| p x }
src.select { |x| x }.each { |*x| p x }
src.each { |*x| p x }
