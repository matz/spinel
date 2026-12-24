# the blockless select!, reject!, keep_if, delete_if of a boxed value, held
# before it is walked: the Enumerator holding the receiver, as a typed
# Array's or Hash's is; a String has no such method
def pick(n) = n == 0 ? [3, 1, 2, 5] : (n == 1 ? {a: 1, b: 2} : "abc")

x = pick(0); e = x.select!; p e.class; p e.size; p e.each { _1 > 1 }; p x
x = pick(0); e = x.reject!; p e.to_a; p e.with_index { |v, i| i == 0 }; p x
x = pick(0); e = x.keep_if; p e.next; p e.each { _1.odd? }; p x
x = pick(0); e = x.delete_if; p e.map { _1 > 2 }; p x
h = pick(1); e = h.select!; p e.each { |k, v| v > 1 }; p h
s = pick(2); p((s.filter! rescue $!.class))
