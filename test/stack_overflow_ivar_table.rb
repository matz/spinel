# The stack runs out in a write of an instance variable of an Array, in a
# Thread. The SystemStackError leaves the lock of the tables free, so a
# later write and read answer. k more frames below the recursion end the
# stack at another place of it. A run that hangs ends at the deadline.
Thread.new do
  sleep 60
  puts "hung"
  $stdout.flush
  exit!(1)
end

def mark(n)
  a = [n]
  a.instance_variable_set(:@mark, n)
  mark(n + 1) + a.size
end

def below(k, n) = k == 0 ? mark(n) : below(k - 1, n) + 1

def after(k)
  begin
    below(k, 0)
  rescue SystemStackError
    a = [k]
    a.instance_variable_set(:@mark, k)
    return a.instance_variable_get(:@mark) == k
  end
  false
end

p (0...16).map { |k| Thread.new { after(k) }.value }.uniq

# The same in a read, which stores little on the stack.
$o = [1]
$o.instance_variable_set(:@m, 1)

def read(n)
  $o.instance_variable_get(:@m)
  r = read(n + 1)
  r + 1
end

def under(k, n) = k == 0 ? read(n) : under(k - 1, n) + 1

def once(k)
  under(k, 0)
  false
rescue SystemStackError
  $o.instance_variable_get(:@m) == 1
end

p (0...48).all? { |k| Fiber.new { once(k) }.resume }

# A second name that no code declares, on an object: its place among the
# declared ones is kept under a Symbol that the write makes.
class Plain
  def initialize = @a = 1
end

FIRST = :"@first#{ARGV.size}"
NAMES = (0...5_000).map { |i| :"@name#{i}" }
PLAIN = NAMES.map { Plain.new.tap { |o| o.instance_variable_set(FIRST, 1) } }
$i = 0

def name(n)
  PLAIN[$i].instance_variable_set(NAMES[$i], n)
  $i += 1
  r = name(n + 1)
  r + 1
end

def beneath(k, n) = k == 0 ? name(n) : beneath(k - 1, n) + 1

def twice(k)
  beneath(k, 0)
  false
rescue SystemStackError
  $i += 1
  PLAIN[0].instance_variable_get(FIRST) == 1
end

p (0...3).all? { |k| $i > 3_000 || Fiber.new { twice(k) }.resume }
