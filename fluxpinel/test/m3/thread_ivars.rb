# The instance variables of a Thread and of a Fiber: a reopened class
# reads and writes them, and each Thread and Fiber keeps its own.

t = Thread.current
t.instance_variable_set(:@a, 1)
p t.instance_variable_get(:@a), t.instance_variable_get(:@b), t.instance_variable_defined?(:@a), t.instance_variables

class Thread
  attr_accessor :acc
  def bump = (@n = (@n || 0) + 1)
end
t.acc = :x
p t.acc, t.bump, t.bump, Thread.main.acc
u = Thread.new { Thread.current.acc = :u; Thread.current.acc }
p u.value, u.acc, t.acc

ts = 8.times.map { |i| Thread.new { Thread.current.acc = "v#{i}"; Thread.pass; Thread.current.acc } }
GC.start
p ts.map(&:value), ts.map(&:acc)

f = Fiber.new { Fiber.current.instance_variable_set(:@s, 5); Fiber.yield 1; 2 }
p f.resume, f.instance_variable_get(:@s), f.instance_variables
class Fiber; attr_accessor :st; end
f.st = { a: 1 }
GC.start
p f.st, Fiber.current.st, f.resume
Fiber.current.st = "root"
p Fiber.current.st, Fiber.new { Fiber.current.st }.resume

p t.remove_instance_variable(:@a), t.instance_variables.sort
