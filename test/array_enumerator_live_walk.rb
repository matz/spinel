# A walk of an Enumerator over an Array reads each element when its turn comes, so the block may add or remove some.
# spinel: gc-stress
def t(n) = puts("#{n}: #{yield.inspect}")
def grow(a, x) = (a << x + 10 if a.size < 4)
t(1) { a = [1, 2]; s = []; e = a.each; e.each { |x| grow(a, x); s << x }; s }
t(2) { a = [1, 2]; s = []; a.each.each { |x| grow(a, x); s << x }; s }
t(3) { a = [1, 2]; s = []; e = a.each_with_index; e.each { |x, i| grow(a, x); s << [x, i] }; s }
t(4) { a = [1, 2]; s = []; e = a.reverse_each; e.each { |x| a.clear if x == 2; s << x }; s }
t(5) { a = [1, 2]; s = []; e = a.each_slice(2); e.each { |x| grow(a, 1); s << x }; s }
t(6) { a = [1, 2]; s = []; e = a.each_index; e.each { |x| grow(a, x); s << x }; s }
t(8) { a = [1, 2]; s = []; e = a.each; e.with_index { |x, i| grow(a, x); s << [x, i] }; s }
t(9) { a = [1, 2]; s = []; [a.each, 1..2].each { |e| e.each { |x| grow(a, x); s << x } }; s }
t(10) { a = [1, 2]; s = []; e = a.map; r = e.each { |x| grow(a, x); s << x; x }; [s, r] }
t(13) { a = [1, 2, 3, 4, 5]; s = []; e = a.each; e.each { |x| a.shift if x == 1; s << x }; s }
t(15) { a = [1, 2]; e = a.each; e.each_with_object([]) { |x, m| grow(a, x); m << x } }
t(20) { a = [1, 2]; e = a.each; [e.with_index { |x, i| grow(a, x) }.equal?(a), a] }
t(21) { a = [1, 2]; s = []; e = a.reverse_each; r = e.with_index(1) { |x, i| a.clear if x == 2; s << [x, i] }; [r, s] }
t(22) { a = [1, 2, 3]; s = []; e = a.each_slice(2); r = e.with_index { |x, i| s << [x, i] }; [r, s] }
t(23) { a = [1, 2, 3]; s = []; e = a.each_with_index; r = e.with_index(2) { |x, i| s << [x, i] }; [r, s] }
t(24) { a = ["a", "b"]; s = []; e = a.each; e.with_index { |x, i| a.delete("b"); s << x }; s }
t(25) { a = [1, 2]; e = a.map; e.with_index { |x, i| x * i } }
t(26) { a = [1, 2]; e = a.select; e.with_index { |x, i| i > 0 } }
t(27) { a = [1, 2]; s = []; e = a.each; r = e.with_index { |x, i| break [x, i] if i == 1; s << x }; [r, s] }
t(28) { a = [3, 4]; s = []; e = a.each; e.next; e.with_index { |x, i| s << x }; [s, e.next] }
t(29) { h = {a: 1}; s = []; e = h.each; r = e.with_index { |(k, v), i| s << [k, v, i] }; [r, s] }
t(30) { a = [1, 2, 3]; s = []; e = a.each_cons(2); e.each { |x| grow(a, 1); s << x }; s }
t(31) { a = [1, 2]; e = a.each; b = e.each { |x| e.each { |y| grow(a, y) } }; b }
t(32) { a = [1, 2]; e = a.each; r = []; e.each { |x| r << (e.next rescue :end) }; r }
t(33) { a = [1, 2, 3]; s = []; e = a.each; begin; e.each { |x| raise "no" if x == 2; s << x }; rescue => x; s << x.message; end; e.each { |x| s << x }; s }
t(34) { a = [1, 2]; s = []; [a.each_with_index, a.each_slice(2), a.reverse_each, a.map, 1..2].each { |e| s << e.each { |x| s << x; 5 } }; s }
t(35) { a = []; s = []; e = a.each; a << 1; e.each { |x| s << x }; e.with_index { |x, i| s << i }; s }
t(36) { a = [1, 2, 3, 4, 5, 6]; s = []; e = a.reverse_each; e.each { |x| a.pop(3) if x == 5; s << x }; s }
t(37) { a = [1, 2, 3, 4]; s = []; e = a.reverse_each; e.each { |x| a.push(8, 9) if x == 3; s << x }; [s, e.next] }
t(38) { a = %w[a b c]; s = []; e = a.reverse_each; e.each { |x| a.unshift("z") if x == "b"; s << x }; s }
t(39) { a = [1.5, 2.5]; s = []; e = a.each; e.each { |x| a << 3.5 if a.size < 3; s << x }; [s, e.size, e.next] }
