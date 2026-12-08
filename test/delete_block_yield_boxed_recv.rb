# A literal block given to delete on a value of more than one class runs as
# a proc (the boxed route calls it for a key the receiver misses), so a
# `yield` inside it reaches the block of the method it is written in.
def mk(i) = [[3, 1, 2], { 3 => 4 }, "hello"][i]
def h(t, a) = t.delete(a) { |x| yield x }
def del(t, a, &b) = t.delete(a, &b)
def g(t, a) = del(t, a) { |x| yield x }
def m(t) = t.sort { |x, y| yield x, y }
def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
show { h(mk(0), 5) { |x| [:h, x] } }
show { h(mk(1), 5) { |x| [:h, x] } }
show { h(mk(0), 3) { |x| [:h, x] } }
show { h(mk(1), 3) { |x| [:h, x] } }
show { h(mk(2), "l") { |x| [:h, x] } }
show { g(mk(0), 5) { |x| [:g, x] } }
show { g(mk(1), 5) { |x| [:g, x] } }
show { g(mk(0), 1) { |x| [:g, x] } }
show { m(mk(0)) { |x, y| y <=> x } }
show { m(mk(1)) { |x, y| y <=> x } }
