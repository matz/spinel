# a range as a condition is a flip-flop, whose state is that of the call of the method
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
def raises(a) = a.map { |i| ((i == 2)..(i == 4 ? raise("x") : false)) ? 1 : 0 rescue :r }
p raises(R)
def broken(a) = a.each { |i| p i if (i == 1)..(i == 3 ? (break :left) : false) }
p broken(R)
p Fiber.new { R.map { |i| (i == 2)..(Fiber.yield(i) if i == 3) ? 1 : 0 } }.then { |f| [f.resume, f.resume(true)] }
def recur(n) = n.zero? ? [] : [((n == 3)..(n == 1)) ? n : 0] + recur(n - 1)
p recur(4)
def begins(a) = [a.map { |i| ((i == 2)..) ? 1 : 0 }, a.map { |i| (..(i == 2)) ? 1 : 0 }]
p begins(R)
(1..10).each do |i|
  puts i if i == 3 .. i == 5
end
(1..10).each { |i| print i, " " unless (i == 3)...(i == 3) }
puts
i = 0
while i < 8
  i += 1
  puts (i == 2)..(i == 4) ? "in #{i}" : "out #{i}"
end
%w[a BEGIN b c END d].each { |l| puts l if l =~ /BEGIN/ .. l =~ /END/ }
def once(i) = (i > 1)..(i > 2) ? :y : :n
p once(1), once(2), once(1), once(3), once(1)
def last(s)
  $_ = s
  %w[a b c d e].select { |l| $_ = l; true if /b/../d/ }
end
p last("x")
def try_twice
  n = 0
  seen = []
  begin
    n += 1
    [1, 2, 3].each { |i| seen << i if (i == 2)..(i == 9) }
    raise "again" if n < 2
  rescue
    retry
  end
  seen
end
p try_twice
def body_retry
  ($n ||= 0)
  $n += 1
  [1, 2, 3].each { |i| print i if (i == 2)..(i == 9) }
  raise "again" if $n < 2
  puts
rescue
  retry
end
body_retry
module Mod
  def self.pick(a) = a.reject { |i| (i > 2)...(i > 2) }
end
p Mod.pick([1, 2, 3, 4, 5, 6])
class << self
  def sing(a) = a.partition { |x| true if (x == :a)..(x == :b) }
end
p sing(%i[z a c b d])
text = "x\n<<\none\ntwo\n>>\ny\n"
text.each_line(chomp: true) { |l| puts l if (l == "<<")..(l == ">>") }
v = nil
p((v..v) ? 1 : 2, (not (v..v)), (v..v && true ? 1 : 2))
t = Thread.new { (1..5).map { |i| (i == 2)..(i == 3) ? 1 : 0 } }
p t.value
