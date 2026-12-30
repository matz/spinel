# A send by a run-time name to an object of more than one class: exit and rand are Kernel functions that Thread,
# Monitor and Random have methods of too, and every other object runs the function.
class R
  def ok(*a) = a
end
def t = (yield rescue [$!.class, $!.message])
def ex = begin; yield; rescue SystemExit => e; [:exit, e.status]; end
def go(r, n, *a) = r.send(n, *a)
def one(r, n, a) = r.send(n, a)
def none(r, n) = r.send(n)
def pub(r, n) = r.public_send(n)
srand 3
[R.new, 3, "s", nil, [1]].each do |r|
  p ex { go(r, "exit") }, ex { go(r, :exit, 4) }, ex { one(r, :exit, false) }, ex { none(r, "exit") }
  p t { go(r, :rand) }.class, t { go(r, :rand, 1) }, t { one(r, "rand", 1) }, t { none(r, :rand) }.class
  p t { pub(r, :exit) }, t { pub(r, "rand") }
  p t { go(r, :exit, 1, 2) }, t { go(r, :rand, 1, 2) }
end
th = Thread.new { sleep }
p go([th, 1][0], "exit").equal?(th), th.join.equal?(th), th.alive?
p none([Random.new(5), 1][0], :rand).class, one([Random.new(5), 1][0], :rand, 1.0).class
p none([Random, 1][0], :rand).class
