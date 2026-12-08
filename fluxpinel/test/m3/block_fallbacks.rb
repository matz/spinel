# A builtin method with a block that no builtin of Fluxpinel takes.

# A method of Enumerable goes to the Array of the elements: of a Hash, of
# a Range with an end and of an Enumerator of a known size.
h = { a: 1, b: 2, c: 4 }
p h.chunk_while { |x, y| x[1] + 1 == y[1] }.to_a
p h.slice_before { |k, v| v.even? }.to_a
p h.uniq { |k, v| v > 1 ? 0 : v }
o = []
p h.cycle(2) { |pair| o << pair[0] }, o
p h.zip([9]) { |s| s }
p (1..8).chunk { |x| x.even? }.to_a.size
p (1..5).slice_when { |a, b| b > a }.to_a
o = []
p (1..3).cycle(2) { |x| o << x }, o
p (1..5).minmax_by { |x| -x }
p [1, 2, 4].each.chunk_while { |x, y| y == x + 1 }.map(&:sum)
p [1, 2, 3].each.uniq { |x| x % 2 }
p 2.upto(4).with_object([]) { |x, memo| memo << x * 2 }
p [[1, 2], [3, 4]].each.with_object({}) { |(a, b), acc| acc[a] = b }

# the methods that answer their receiver
o = []
r = (1..3).each_cons(2) { |s| o << s }
p o, r

# A method that does not read its block runs as with no block.
a = [1, 2, 3]
p a.push(8) { }, a.prepend { }, a.slice(1) { }
p [1, 2].map.to_a { |x| 0 }
p "ab".upcase { }

# The methods of the prelude.
p [1, 2, 4, 5, 7].slice_before { |x| x.even? }.to_a
p [1, 2, 4, 5, 7].slice_after { |x| x.even? }.to_a
p [1, 2, 4, 5, 7].rfind { |x| x < 5 }, [1, 2].rfind { |x| x > 5 }
p [1, 2].to_set { |x| x * 2 }.to_a
p [1, 2].fetch_values(9) { |i| [i] }
o = []
p "a,b".split(",") { |s| o << s }, o
o = []
p "ab".chars { |c| o << c }, o
o = []
p "a\nb".lines(chomp: true) { |l| o << l }, o
o = []
p 1.upto(3.5) { |i| o << i }, 3.downto(1.5) { |i| o << i }, o

# Enumerator.produce and Enumerator.product
p Enumerator.produce(1) { |n| n + 1 }.take(3)
p Enumerator.produce([0, 1]) { |a, b| [b, a + b] }.first(3)
p Enumerator.produce(1) { |n| n + 1 }.take_while { |n| n < 5 }
p Enumerator.produce(1) { |n| raise StopIteration if n > 2; n + 1 }.to_a
p Enumerator.produce { 7 }.take(2)
p Enumerator.produce(1) { |n| n + 1 }.lazy.map { |x| x * 2 }.first(2)
o = []
p Enumerator.product([1, 2], [3]) { |a, b| o << [a, b] }, o
