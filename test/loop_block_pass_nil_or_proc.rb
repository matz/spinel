# loop(&x) where x is nil at one call and a proc at another: the proc
# runs, and nil returns the Enumerator
# (ends the program if a loop does not return)
Thread.new { sleep 20; puts "watchdog: a loop did not return"; $stdout.flush; exit!(1) }

def run(x) = loop(&x)

n = 0
p run(nil).class
p run(nil).size
run(proc { n += 1; raise StopIteration if n == 3 })
p n

def pick(flag)
  m = 0
  b = flag ? proc { m += 1; raise StopIteration if m == 2 } : nil
  r = loop(&b)
  [r.class, m]
end
p pick(true)
p pick(false)

class Runner
  def initialize(b) = @b = b
  def go = loop(&@b)
end
k = 0
p Runner.new(nil).go.class
Runner.new(proc { k += 1; raise StopIteration if k == 4 }).go
p k

$ticks = 0
def tick
  $ticks += 1
  raise StopIteration if $ticks == 5
end
tm = method(:tick)
loop(&tm)
p $ticks

def own(&blk) = loop(&blk)
p own.class
j = 0
own { j += 1; break if j == 6 }
p j

def stmt(x)
  loop(&x)
  :after
end
i = 0
p stmt(proc { i += 1; raise StopIteration if i == 7 })
p i
p stmt(nil)

begin
  run(5)
rescue TypeError => e
  puts e.message
end

class Box
  def initialize = @n = 0
  attr_reader :n
  def mk3 = proc { @n += 1; raise StopIteration if @n == 3 }
  def mk2 = mk3
  def make = mk2
end
box = Box.new
run(box.make)
p box.n

# a parenthesized block-pass runs its statements once
q = 0
z = proc { raise StopIteration }
p loop(&(z))
p loop(&(q += 1; z))
p q

# a Hash's lambda takes one argument, and loop yields none
def try_loop
  yield
rescue ArgumentError, LocalJumpError => e
  puts "#{e.class}: #{e.message}"
end
h = { "a" => 1 }
try_loop { run({ 1 => 2 }) }
try_loop { loop(&h) }
try_loop { loop(&{ 3 => 4 }) }

# a break in a proc given to loop
try_loop { p loop(&proc { break 42 }) }
try_loop { held = proc { break 42 }; p loop(&held) }

# a call that returns nil runs once, and loop returns the Enumerator
$acts = 0
def act
  $acts += 1
  nil
end
p loop(&act).class
p $acts

# a lambda's return and break leave the lambda, and the loop goes on
def lam_return
  i = 0
  loop(&lambda { i += 1; return i if i == 3; raise StopIteration if i > 7 })
  [:after, i]
end
p lam_return
def arrow_return
  i = 0
  loop(&-> { i += 1; return i if i == 3; raise StopIteration if i > 7 })
  [:after, i]
end
p arrow_return
def lam_break
  i = 0
  loop(&lambda { i += 1; break if i == 3; raise StopIteration if i > 7 })
  [:after, i]
end
p lam_break

# a Hash from a call, an instance variable or a constant
def make_hash = { 1 => 2 }
@held_hash = { 1 => 2 }
HELD_HASH = { 1 => 2 }
try_loop { loop(&make_hash) }
try_loop { loop(&@held_hash) }
try_loop { v = loop(&HELD_HASH); p v }

# a value with no conversion raises TypeError where the call runs
def try_conv
  yield
rescue TypeError => e
  puts e.message
end
def make_true = true
@held_int = 5
try_conv { v = loop(&5); p v }
try_conv { loop(&true) }
try_conv { v = loop(&make_true); p v }
try_conv { v = loop(&@held_int); p v }
try_conv { loop(&Object) }
try_conv { v = loop(&ARGV); p v }

# a proc from a call in one arm of a conditional, nil in the other
def make_stop = proc { raise StopIteration }
def either(flag) = loop(&(flag ? make_stop : nil))
p either(true)
p either(false).class
