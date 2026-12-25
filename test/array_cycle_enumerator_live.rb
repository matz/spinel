# a blockless cycle(n)'s Enumerator reads the Array as it is walked
a = [1, 2]
en = a.cycle(2)
a << 3
p en.to_a, en.size, en
r = []
en.each { |x| r << x; a << 9 if a.size < 5 }
p r
b = [1, 2, 3]
e2 = b.cycle(3)
got = [e2.next]
b.pop
4.times { got << e2.next }
p got
e2.rewind
p e2.next, e2.peek
c = ["x", "y"]
e3 = c.cycle(2)
c.clear
p e3.to_a, e3.size, e3.first(1)
d = []
e4 = d.cycle(2)
p e4.to_a, e4.size
d << 1
p e4.first(2), e4.size
p [1, 2].cycle(0).to_a, [1, 2].cycle(-1).size, [1, 2].cycle(2).with_index.to_a
p [1, 2].cycle(2).each { }, [1, 2].cycle(3).lazy.map { |x| x + 1 }.first(3), [1, 2].cycle.each_slice(3).first(2)
x = [[1, 2], 1][0]
e5 = x.cycle(2)
x << 3
p e5.to_a, e5.size, e5.map { |v| v * 2 }
f = [1.5, 2.5].cycle(2)
p f.to_a, f.next, f.next, f.next, f.next
begin
  f.next
rescue StopIteration
  puts "done"
end
# walks made from one that a box holds
en = [[1, 2].cycle(3), 1][0]
p en.each.first(3), en.each_entry.first(3), en.reverse_each.first(2), en.each.next, en.map.with_index { |v, i| v * i }
