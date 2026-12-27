# a range as a condition (a flip-flop), and a regexp literal as one, which matches $_
R = (1..12).to_a
def two(a, x, y) = a.select { |i| true if (i == x)..(i == y) }
def three(a, x, y) = a.select { |i| true if (i == x)...(i == y) }
[[3, 5], [3, 3], [3, 99], [5, 3], [99, 1]].each { |x, y| p two(R, x, y), three(R, x, y) }
p two(R + R, 3, 5), three(R + R, 3, 3)
# the state is that of the call
def once(i) = ((i == 1)..(i == 3)) ? :on : :off
p [1, 2, 3, 4].map { |i| once(i) }
def log(l, v) = ($log << l; v)
$log = []
def order = 5.times.map { |i| log("a#{i}", i == 1)..log("b#{i}", i == 3) ? 1 : 0 }
p order, $log
$log = []
def order3 = 5.times.map { |i| log("a#{i}", i == 1)...log("b#{i}", i == 1 || i == 3) ? 1 : 0 }
p order3, $log
def both(a) = a.map { |i| [(i % 4 == 0)..(i % 4 == 2) ? 1 : 0, (i % 3 == 0)...(i % 3 == 0) ? 1 : 0] }
p both(R)
def forms(a)
  r = []
  a.each { |i| r << i unless (i == 2)..(i == 4) }
  a.each { |i| r << -i if !((i == 2)..(i == 4)) }
  i = 0
  i += 1 while i < 3 || ((i == 3)..(i == 9))
  r << i
  a.each { |j| r << j if (j == 1)..(j == 2) and j.odd? }
  r
end
p forms(R)
def procs
  f = ->(i) { (i == 1)..(i == 3) ? :on : :off }
  g = proc { |i| f.(i) }
  [f.(1), f.(2), g.(2), g.(3), f.(4)]
end
p procs, procs
def maker = ->(i) { true if (i == 1)..(i == 3) }
a, b = maker, maker
p a.(1), b.(2), a.(2), b.(1), a.(3), a.(4), b.(4)
def nested(a) = a.each_slice(4).map { |s| s.map { |i| (i == 3)..(i == 6) ? i : 0 } }
p nested(R)
class Meth
  define_method(:dm) { |i| (i == 1)..(i == 3) ? :on : :off }
  R.each { |i| print i if (i == 2)..(i == 3) }
  puts
end
p [1, 2, 3, 4].map { |i| Meth.new.dm(i) }
R.each { |i| print i, " " if (i == 5)..(i == 7) }
puts
p [1, 2, 3, 4].map { |i| eval("(i == 1)..(i == 3) ? :on : :off") }
def raises(a) = a.map { |i| ((i == 2)..(i == 4 ? raise("x") : false)) ? 1 : 0 rescue :r }
p raises(R)
def broken(a) = a.each { |i| p i if (i == 1)..(i == 3 ? (break :left) : false) }
p broken(R)
p Fiber.new { R.map { |i| (i == 2)..(Fiber.yield(i) if i == 3) ? 1 : 0 } }.then { |f| [f.resume, f.resume(true)] }
def recur(n) = n.zero? ? [] : [((n == 3)..(n == 1)) ? n : 0] + recur(n - 1)
p recur(4)
def begins(a) = [a.map { |i| ((i == 2)..) ? 1 : 0 }, a.map { |i| (..(i == 2)) ? 1 : 0 }]
p begins(R)
# $_
def last(s)
  $_ = s
  [(1 if /b(.)/), $1, (/z/ ? :y : :n), !/b/, (:x unless /a/), (/a/ && /c/), $~ && $~[0]]
end
p last("abcd"), last("xyz"), last(nil)
$_ = "k3"
x = 3
p((1 if /k#{x}/), (1 if /k#{x + 1}/), (/K/i ? 1 : 2), $~[0])
p %w[a b c d e].select { |l| $_ = l; true if /b/../d/ }
$_ = 5
begin
  p((1 if /5/))
rescue TypeError => e
  puts e.message
end
$_ = :sym
p((1 if /y/))
