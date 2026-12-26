# With a method_missing in one exception class, a missing name on an exception
# of another class raises for the name called, with its receiver and arguments.
class E < StandardError
  def method_missing(n, *a) = [:e, n, a]
end

def t(v)
  p yield(v)
rescue NoMethodError => e
  p e.name, e.message, e.args, e.receiver.class
rescue ArgumentError => e
  p e.message
end

[SystemExit.new(3), KeyError.new("k"), RuntimeError.new("r"), FrozenError.new("f"), E.new].each do |v|
  xs = [1, 2]
  t(v) { |o| o.zork }
  t(v) { |o| o.zork(*xs) }
  t(v) { |o| o.zork(k: 1) }
  t(v) { |o| o.zork(1) { } }
  t(v) { |o| o.name }
  t(v) { |o| o.key }
  t(v) { |o| o.args }
  t(v) { |o| o.path }
  t(v) { |o| o.value }
end

# a class without the hook raises with the arguments of the call as written
def u
  p yield
rescue NoMethodError => e
  p e.name, e.args
end
h = { a: 1 }
u { SystemExit.new(3).zork(**h) }
u { SystemExit.new(3).zork(1, **h, b: 2) }
u { SystemExit.new(3).zork(**{}) }
u { SystemExit.new(3).zork(1, **{}) }
e0 = {}
u { SystemExit.new(3).zork(**e0) }
u { SystemExit.new(3).zork("s" => 1) }
u { SystemExit.new(3).zork(*[1, 2]) }
u { SystemExit.new(3).zork(0, *[1, 2], k: 3, **h) }
u { SystemExit.new(3).zork(*[], **{}) }
u { SystemExit.new(3).zork(1) { } }
u { SystemExit.new(3).zork(k: 1) { } }
pr = proc { }
u { SystemExit.new(3).zork(k: 1, &pr) }
u { SystemExit.new(3).name(k: 1) }
u { SystemExit.new(3).zork(k: 4) }
u { SystemExit.new(3).zork(5, k: 6) }

# a literal block keeps its captures on the way to a hook that returns it
class StandardError
  def method_missing(n, *a, &b) = b
end
def m
  base = 40
  p RuntimeError.new.key { |x; temp| temp = base + x; temp }.call(2)
end
m
base = 40
[1].each { p RuntimeError.new.key { |x; temp| temp = base + x; temp }.call(2) }
p RuntimeError.new.key { |x; temp| temp = base + x; temp }.call(2)
