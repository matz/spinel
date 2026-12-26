# find, take_while, group_by and the like with no block, on an Enumerator: a new Enumerator over it
en = [1, 2, 3, 1].each
p en.find, en.detect, en.find_index, en.take_while, en.drop_while, en.group_by, en.partition
p en.min_by, en.max_by, en.minmax_by, en.flat_map, en.collect_concat, en.filter_map, en.each_entry
p en.find.size, en.take_while.size, en.group_by.size, en.each_entry.size
p en.find.each { |x| x > 1 }, en.find_index.each { |x| x > 1 }, en.group_by.each { |x| x.odd? }
p en.take_while.each { |x| x < 3 }, en.drop_while.each { |x| x < 3 }
t = en.take_while
p t.with_index { |x, i| i < 2 }, t.next, t.to_a
d = en.drop_while
p d.with_index { |x, i| i < 2 }, d.each { |x| x < 2 }
# nothing is walked until it is asked
gen = Enumerator.new { |y| puts "walk"; y << 1; y << 2 }
f = gen.find_index
g = gen.partition
w = gen.take_while
puts "made"
p f.next, g.each { |x| x > 1 }, w.each { |x| x < 2 }
p (1..).each.find.each { |x| x > 3 }, (1..).each.take_while.each { |x| x < 3 }
# chained, and on other receivers
p [3, 1].each_with_index.min_by.each { |x, i| x }, "ab".each_char.find, 3.times.find
p({a: 1}.each.find.each { |k, v| v == 1 })
# read out of a container
x = [[1, 2, 3].each, 1][0]
p x.find, x.take_while, x.drop_while
p x.find.each { |v| v > 1 }, x.take_while.with_index { |v, i| i < 2 }
a = [[1, 2, 3], 1][0]
p a.take_while, a.take_while.with_index { |v, i| i < 2 }, a.find.each { |v| v > 1 }
b = [gen, 1][0]
u = b.group_by
puts "made"
p u.each { |v| v }
# stopping early runs the source's ensure
$closed = 0
src = Enumerator.new do |y|
  y << 1
  y << 2
  y << 3
ensure
  $closed += 1
end
tw = src.take_while
p tw.with_index { |x, i| i < 1 }, $closed
p tw.with_index { |x, i| break 7 }, $closed
dw = src.drop_while
p((dw.with_index { |x, i| raise "stop" } rescue $!.message), $closed)
p dw.with_index { |x, i| i < 1 }, $closed
fi = src.find
p fi.with_index { |x, i| break 8 }, $closed
# the size block is asked when the size is
sized = Enumerator.new(-> { puts "asked"; 3 }) { |y| y << 1 }
p sized.find.size
gr = sized.group_by
puts "made"
p gr.size
# find stops on an answer that is true
p (1..).each.find.with_index { |x, i| break x }, (1..).each.find.with_index { |x, i| i > 2 }
p [5, 6, 7].each.find.with_index { |x, i| i == 1 }, [5, 6, 7].each.find_index.with_index { |x, i| x == 7 }, [5].each.detect.with_index { |x, i| nil }
p src.find.with_index { |x, i| x == 2 }
fd = [1, 2, 3].each.find
p fd.next
fd.feed(true)
p((fd.next rescue $!.result))
# an Array is read as it is walked
ar = [1, 2]
p ar.each.take_while.with_index { |x, i| ar[1] = 9 if i == 0; true }, ar
ar = [1, 2]
p ar.each.drop_while.with_index { |x, i| ar[1] = 9 if i == 0; i == 0 }
p [10].each.with_index.take_while.each { |item| item.is_a?(Array) }
# each_byte reads the String's bytes as it is walked
st = +"ab"
bw = st.each_byte.take_while
p bw.each { |b| st.setbyte(1, 122) if b == 97; true }
st = +"ab"
bf = st.each_byte.find
p bf.each { |b| st.setbyte(1, 122) if b == 97; b > 97 }
# the answers fed to #next make the result
def fed(e, *answers)
  answers.each { |a| e.next; e.feed(a) }
  e.next
rescue StopIteration => x
  x.result
end
p fed([1, 2].each.map, :a, :b), fed([1, 2].each.flat_map, [1, 2], 3), fed([1, 2].each.filter_map, nil, 3)
p fed([1, 2].each.select, false, true), fed([1, 2].each.reject, false, true), fed([1, 2].each.partition, true, false)
p fed([1, 2, 3].each.group_by, :a, :b, :a), fed([1, 2].each.sort_by, 5, 3)
p fed([1, 2].each.min_by, 5, 3), fed([1, 2].each.max_by, 5, 3), fed([1, 2].each.minmax_by, 5, 3)
p fed((1..2).each.group_by, :a, :b), fed(Enumerator.new { |y| y << 1; y << 2; :z }.map, :a, :b)
p fed([].each.minmax_by), fed([].each.group_by), fed([].each.partition)
st = +"ab"
bw = st.each_byte.take_while
p bw.with_index { |b, i| st.setbyte(1, 122) if i == 0; true }
st = +"ab"
bw = st.each_byte.take_while
p bw.next
bw.feed(true)
st.setbyte(1, 122)
p bw.next
# a walk that feeds nothing answers nil for every element
en = [3, 1, 2].each
p en.min_by.to_a, en.max_by.to_a, en.minmax_by.to_a, en.sort_by.to_a, en.group_by.to_a, en.partition.to_a, en.flat_map.to_a
p fed(en.min_by, nil, nil, nil), fed(en.minmax_by, nil, nil, nil), fed(en.sort_by, nil, nil, nil)
p((fed(en.min_by, 1, nil, 2) rescue $!.class), (fed(en.sort_by, 1, nil, 2) rescue $!.class))
