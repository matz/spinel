# spinel: int64
# The size block of a to_enum on an Array, Hash, Range, Integer or String, and of what is built on that Enumerator.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
e = [1, 2].to_enum { 5 }
t(1) { [e, e.next, e.next, e.size] }
t(2) { e.with_index.size }
t(3) { e.each_slice(2).size }
t(4) { e.each_cons(2).size }
t(5) { e.with_index(1).to_a }
t(6) { e.each { |x| x } }
t(7) { e.rewind.next }
def s(x) = x.to_enum { 9 }
t(10) { s([1, 2]).size }
t(11) { s({ a: 1 }).size }
t(12) { s([3].each).size }
t(14) { s([1, 2]).map { |x| x + 1 } }
def m(x) = x.to_enum(:map) { 2.5 }
t(15) { m([1, 2]).size }
t(16) { m([1, 2]).with_index { |x, i| x * i } }
t(19) { (1..).to_enum { 3 }.size }
t(20) { (1..).to_enum { 3 }.first(2) }
t(22) { [1, 2].to_enum(:each_slice, 2) { 6 }.size }
t(23) { 3.to_enum(:times) { 11 }.size }
t(24) { "ab\nc".to_enum(:each_line) { 12 }.size }
t(25) { [1, 2].to_enum { raise "no" }.size }
t(26) { [1, 2].to_enum { "str" }.size }
t(27) { [1, 2].to_enum { 2**70 }.size }
t(28) { ([1, 2].to_enum { 5 } + [3]).size }
t(29) { [1, 2].to_enum { 5 }.cycle.size }
x = nil
t(31) { x&.to_enum { 5 } }
t(33) { [1, 2].to_enum { 5 }.freeze.frozen? }
def walk(a)
  return a.to_enum(:each) { a.size * 2 } unless block_given?
  a.each { |v| yield v }
end
t(34) { w = [1, 2]; f = walk(w); w << 3; [f.size, f.to_a] }
t(42) { "ab".enum_for(:each_char) { 7 }.size }
t(44) { { a: 1 }.to_enum(:each_pair) { 9 }.size }
t(45) { (1..3).to_enum { 4 }.size }
t(46) { [1, 2].to_enum { size * 3 }.size }
t(47) { [1, 2].to_enum { nil }.size }
t(48) { [1, 2].to_enum { 5 }.to_a }
t(49) { e = [3, 4].to_enum(:map) { 6 }; [e.size, e.with_index { |x, i| x * i }] }
t(410) { k = 8; [1].to_enum { k + 1 }.size }
t(412) { n = 0; e = [1].to_enum { n += 1 }; [e.size, e.size, n] }
t(50) { b = [3].each; c = s(b); [b.size, c.size, c.to_a] }
# an Enumerator over each_with_object keeps its memo in the copy given a size
t(51) { b = (1..2).each_with_object(17); c = s(b); [c.size, c.to_a, c.each { |x, m| x }] }
# windows over a String's Enumerator count by the size given
t(52) { w = +"ab"; w << "c"; e = s(w.each_char); [e.size, e.each_slice(2).size, e.each_cons(2).size, e.with_index.size, e.each_slice(2).to_a] }
# rewinding the copy rewinds the Enumerator it was made from
t(53) { b = [1, 2].each; b.next; c = s(b); c.rewind; b.next }
t(54) { b = [1, 2, 3].each; b.next; c = s(b); x = [c.next, b.next]; c.rewind; x + [c.next, b.next] }
t(55) { b = (1..3).each_with_object(5); b.next; c = s(b); c.rewind; [b.next, c.size] }
