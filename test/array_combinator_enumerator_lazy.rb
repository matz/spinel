# spinel: int64
# a blockless permutation, combination or a repeated form makes its tuples as it is walked, from the Array as it is then
a = [1, 2]
ens = [a.permutation, a.permutation(1), a.combination(2), a.repeated_combination(2), a.repeated_permutation(2)]
a << 3
ens.each { |en| p en, en.size, en.to_a }
b = (1..40).to_a
p b.permutation.size, b.combination(20).size, b.repeated_permutation(30).size, b.repeated_combination(12).size
p b.permutation.first[39], b.combination(20).first(2).map(&:sum), b.repeated_permutation(30).next.size
c = ["x", "y", "z"]
en = c.combination(2)
p en.next
c << "w"
p en.next, en.next, (en.next rescue "done")
en.rewind
c.map!(&:upcase)
p en.next, en.size, en.to_a.size
m = [1, "a", nil, 2.5]
p m.permutation(2).to_a, m.combination(3).size, m.combination(3).first(2), m.permutation(3).take(1), m.repeated_combination(2).to_a
p [1, nil, 3].combination(2).to_a, [1, nil, 3].permutation(2).to_a.size
[-1, 0, 1, 4].each do |k|
  p [1, 2].permutation(k).to_a, [1, 2].combination(k).to_a, [].permutation(k).to_a, [].repeated_permutation(k).to_a
  p [1, 2].permutation(k).size, [1, 2].combination(k).size, [1, 2].repeated_permutation(k).size, [1, 2].repeated_combination(k).size
  p [].permutation(k).size, [].combination(k).size, [].repeated_permutation(k).size, [].repeated_combination(k).size
end
p [1, 2, 3].permutation(3).to_a, [1, 2, 3].permutation(2).each { }, [1, 2].combination(1).with_index.to_a
p [1, 2, 3].combination(2).map(&:sum), [1, 2, 3].combination(2).with_index.map { |x, i| x.sum * i }
p [1, 2, 3].combination(2).lazy.map(&:sum).first(2), [3, 4].permutation.each_with_index.to_a, [1, 2, 3].combination(2).each_slice(2).to_a
x = [[1, 2], 1][0]
en = x.combination(1)
x << 3
p en, en.size, en.to_a
p x.permutation(9).size, x.permutation.size, x.repeated_permutation(2).first(2)
one = [1, 2]
en = one.combination(1)
p en.next
one << 3
p en.next, en.next
y = [5, [1]][0]
begin
  y.combination(1)
rescue NoMethodError => e
  puts e.message
end
begin
  y.combination((puts "arg"; "bad".dup))
rescue NoMethodError => e
  puts e.message
end
# one made over it counts from the Array too, and inspects nested in it
c = [1, 2, 3]
en = c.combination(2).with_index
sl = c.combination(2).each_slice(2)
p en, en.size, sl, sl.size
c << 4
p en.size, sl.size, c.combination(2).each_cons(2), c.combination(2).each_cons(2).size
p c.permutation.with_index(1), c.permutation.each_with_index, c.permutation.each_with_index.size, c.permutation.each_entry, c.permutation.each_entry.size
p c.permutation.with_object([]).size, c.permutation.each_slice(4).with_index, c.permutation.each_slice(4).with_index.size
p c.combination(2).cycle, c.combination(2).cycle.size, [].permutation(1).cycle.size, c.combination(2).cycle.first(7)
big = (1..30).to_a.permutation
p big.each_slice(7).size, big.each_cons(7).size, big.with_index.size
# an Integer Array given another kind of element while it is walked
def ints(n) = n > 0 ? (1..2).to_a : "s"
a = ints(1)
en = a.combination(1)
p en.next
a[1] = "x"
p en.next, en.to_a, en.size
b = ints(1)
en = b.combination(2)
b[0] = "x"
p en.to_a
memo = [1, 2].combination(1).each_with_object([])
p memo.with_index, memo.with_index.size, [1, 2].permutation(0).to_a, [1, 2].permutation(0).next
