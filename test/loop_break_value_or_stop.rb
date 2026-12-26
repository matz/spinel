# A loop with a `break value` that a StopIteration ends answers that exception's result, as one without a break does
def pull(e) = e.next
def answer(e, v)
  loop do
    pull(e)
    break v
  end
end
e = [7].each
p answer(e, 42), answer(e, 42)

ans = loop { raise StopIteration if ARGV.empty?; break 42 }
p ans
none = [].each
p [loop { pull(none); break 4.5 }]
p [loop { pull(none); break true }]
p [loop { pull(none); break "s" }]
p [loop { pull(none); break :s }]
gen = Enumerator.new { |y| :done }
p loop { pull(gen); break [1] }

# the value of the break is as it was
e = [1, 2, 3].each
sum = 0
got = loop do
  n = pull(e)
  sum += n
  break n * 10 if n == 2
end
p got + 1, sum
n = 0
p(loop { n += 1; break n if n > 4 } + 1)

# one loop's answer is what another pulls from
none = [].each
first = loop { pull(none); break 1 }
p first
begin
  p loop { first.peek; break 2 }
rescue NoMethodError => e
  p e.class
end
inner = Enumerator.new { |y| [].each }
third = loop { pull(inner); break 3 }
p [loop { third.next; break 4 }]

# nor is the result lost where no break gives a value
def drain(e) = loop { pull(e) }
def drain_tail(e)
  e.size
  loop { pull(e) }
end
done = Enumerator.new { |y| y << 1; 42 }
p loop { pull(done) }, drain(done), drain_tail(done)
p Integer(loop { pull(done); break nil })
x = loop { pull(done); break }
p x

# ... nor where the loop ends an expression that is read
x = (0; loop { pull(done) })
p x
x = if done then loop { pull(done) } end
p x
x = begin
  loop { pull(done) }
rescue ArgumentError
  0
end
p x
p [1].map { loop { pull(done) } }
x = case done
    when Enumerator then loop { pull(done); break nil }
    end
p x

# a test of the answer's class reads what the loop answered
list = Enumerator.new { |y| [1, 2] }
x = loop { pull(list); break 1 }
if x.is_a?(Array)
  p x.sum
else
  p :not_an_array
end

# a condition, a collection and an explicit Kernel read it as well
while loop { pull(done); break false }
  p :while_body
  break
end
until loop { pull(done); break nil }
  p :until_body
  break
end
for v in loop { pull(list); break [0] }
  p v
end
case 42
when loop { pull(done); break 0 } then p :when_matched
else p :no_match
end
p Kernel.loop { pull(done); break 1 }
p Kernel.loop { pull(done) }

# the helper a subclass overrides, one only it defines, and a module's
class Walk
  def go; x = loop { step }; x; end
  def run; loop { tick }; :ended; end
  def count; loop { only_below }; end
  def step = raise(ArgumentError, "abstract")
  def tick = 1
end
module Stops
  def only_below = raise(StopIteration)
end
class Walk2 < Walk
  include Stops
  def step = raise(StopIteration)
  def tick = raise(StopIteration)
end
p Walk2.new.go, Walk2.new.run, Walk2.new.count

# the helper called by an alias, a chain of them, and a subclass's
class Named
  def finish_iteration = raise(StopIteration)
  def other = raise(StopIteration)
  def nxt = 1
  alias step finish_iteration
  alias step2 step
  def go; x = loop { step }; x; end
  def go2; loop { step2 }; :ended2; end
  def go3; loop { nxt }; :ended3; end
end
class Named2 < Named
  alias nxt other
end
p Named.new.go, Named.new.go2, Named2.new.go3
def ended(n) = loop { n.nxt }
p ended(Named2.new)
