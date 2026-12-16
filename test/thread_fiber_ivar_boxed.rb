# A Thread and a Fiber keep the instance variables that a reflection call
# sets on a receiver whose class is not known statically; the set used to
# raise NotImplementedError.
def mark(x, v) = x.instance_variable_set(:@mark, v)
def marked(x) = x.instance_variable_get(:@mark)

t = [Thread.current, 1][0]
mark(t, [1, 2])
GC.start
p marked(t), t.instance_variables, t.instance_variable_defined?(:@mark)
p marked([Thread.main, 1][0])

u = [Thread.new { 1 }, 1][0]
mark(u, "u")
p marked(u), u.value, marked(t)

f = [Fiber.new { 1 }, 1][0]
mark(f, { k: "s" })
GC.start
p marked(f), f.resume, f.instance_variables
g = [Fiber.new { 2 }, 1][0]
p marked(g), g.instance_variable_defined?(:@mark)

# The main thread and the root fiber are static. Both still carry a frozen bit.
root = [Fiber.current, 1][0]
mark(root, :root)
p marked([Fiber.current, 1][0]), marked(t)
def check_freeze(x)
  p x.frozen?
  x.freeze
  p x.frozen?
end
check_freeze(t)
check_freeze(root)
GC.start
p t.frozen?, root.frozen?
