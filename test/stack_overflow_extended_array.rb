# The stack runs out where an Array is extended again, in a Fiber. The
# SystemStackError leaves the lock of the table of marks free, so a later
# extend and a call of the module's method answer. k more frames below the
# recursion end the stack at another place of it. A run that hangs ends at
# the deadline.
module Mark
  def mark = 7
end

MARKED = [1, 2]
MARKED.extend(Mark)

Thread.new do
  sleep 60
  puts "hung"
  $stdout.flush
  exit!(1)
end

def deep(n)
  MARKED.extend(Mark)
  r = deep(n + 1)
  r + 1
end

def below(k, n) = k == 0 ? deep(n) : below(k - 1, n) + 1

def after(k)
  below(k, 0)
  false
rescue SystemStackError
  MARKED.extend(Mark)
  MARKED.mark == 7
end

p (0...8).all? { |k| Fiber.new { after(k) }.resume }
