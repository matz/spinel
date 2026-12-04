# A Method of a Kernel function handed to a method, or read through an
# expression, takes the arguments its caller gives: printf formats them,
# raise raises the class it is given, and exit, abort, putc and sleep are
# Kernel's own.
def run(m, *a) = m.call(*a)
def run2(m) = m.call("%s!\n", "hey")
def id(x) = x

run2(method(:printf))
pf = method(:printf)
(nil; pf).call("%s-%d\n", "a", 1)
run(method(:printf), "%05.1f\n", 3.14159)
p run(method(:printf))

def raise_it(m) = m.call(ArgumentError, "bad")
begin
  raise_it(method(:raise))
rescue ArgumentError => e
  p e.message
end
r = method(:raise)
begin
  id(r).call(ArgumentError, "bad2")
rescue ArgumentError => e
  p e.message
end

m = method(:exit)
begin
  m.call(3)
rescue SystemExit => e
  p e.status
end
begin
  run(method(:exit))
rescue SystemExit => e
  p e.status
end
m = method(:abort)
begin
  m.call("bye")
rescue SystemExit => e
  p e.status
end
m = method(:putc)
m.call("x")
m.call(65)
run(method(:putc), "yz")
puts
p run(method(:sleep), 0)
p method(:exit).owner, method(:putc).owner

def fwd(*r) = printf(*r)
fwd("%d+%d\n", 1, 2)
def ex(*r) = exit(*r)
begin
  ex(4)
rescue SystemExit => e
  p e.status
end
def pc(*r) = putc(*r)
pc("q")
pc(10)
