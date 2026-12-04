# keep_if, select!, filter!, reject! and delete_if with a block pass on a
# boxed receiver: an Array's block takes each element, a Hash's the key and
# the value, the receiver is changed in place, and the bang forms return nil
# where nothing was removed. A String and nil raise NoMethodError. With a
# named block, an anonymous one, and through a forwarder with a run-time
# name. select, filter and reject hand a Hash's block the key and the value
# too, and return a new Array or Hash.
def t = (yield) rescue [$!.class, $!.message]
def kp(o, &b) = o.keep_if(&b)
def sl(o, &b) = o.select!(&b)
def fl(o, &b) = o.filter!(&b)
def rj(o, &b) = o.reject!(&b)
def di(o, &b) = o.delete_if(&b)
def an(o, &) = o.keep_if(&)
def go(o, m, &b) = o.__send__(m, &b)
[[7, 3], [[7, 8], 3], "s", nil].each do |v|
  p t { kp(v.dup) { |x| x != 3 } }, t { sl(v.dup) { |x| x != 3 } }, t { fl(v.dup) { |x| x != 3 } }
  p t { rj(v.dup) { |x| x == 3 } }, t { di(v.dup) { |x| x == 3 } }, t { an(v.dup) { |x| x != 3 } }
  p t { sl(v.dup) { |x| true } }, t { rj(v.dup) { |x| false } }, t { kp(v.dup) { |x| true } }
end
h = { a: 3, b: 4 }
[h, { "k" => 3 }].each do |v|
  p t { kp(v.dup) { |k, w| w != 3 } }, t { sl(v.dup) { |k, w| w != 3 } }, t { fl(v.dup) { |k, w| k == :b } }
  p t { rj(v.dup) { |k, w| w == 3 } }, t { di(v.dup) { |k, w| w == 3 } }, t { an(v.dup) { |k, w| w != 3 } }
  p t { sl(v.dup) { |k, w| true } }, t { rj(v.dup) { |k, w| false } }
end
c = [[7, 8], 3, 4]
r = kp([c, "s"][0]) { |x| x != 3 }
p r.equal?(c), c
d = { a: 3, b: 4 }
r = di([d, [1]][0]) { |k, w| w == 3 }
p r.equal?(d), d
a = [7, 8]
go(a, :each) { |x| x }
c = [[7, 8], 3]
p(go(c, :keep_if) { |x| x != 3 }, c)
c = [[7, 8], 3]
p(go(c, :select!) { |x| [1, "s"] }, go(c, :reject!) { |x| x == 3 }, go(c, :delete_if) { |x| x == 3 }, c)
[:keep_if, :delete_if].each { |m| x = [5, 3]; p(go(x, m) { |e| e == 3 }) }
def sl2(o, &b) = o.select(&b)
def fl2(o, &b) = o.filter(&b)
def rj2(o, &b) = o.reject(&b)
def an2(o, &) = o.select(&)
[h, { "k" => 3 }, [7, 3], [[7, 8], 3], "s", nil].each do |v|
  p t { sl2(v) { |k, w| w != 3 } }, t { fl2(v) { |k, w| k == :b } }, t { rj2(v) { |k, w| w == 3 } }, t { an2(v) { |k, w| w != 3 } }
  p t { sl2(v) { |x| x != 3 } }, t { rj2(v) { |x| x == 3 } }
end
p h
