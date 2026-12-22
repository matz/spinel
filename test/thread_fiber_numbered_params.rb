# `_1`, `_2` and `it` in a Thread's or a Fiber's block take the block's
# arguments, as named parameters do.
class Person
  def own = "own"
end

p Thread.new(5) { _1 }.value
p Thread.new(5) { it }.value
p Thread.new(5, 6) { [_1, _2] }.value
p Thread.new(5, 6) { _1 }.value
p Thread.new(5, 6) { it }.value
p Thread.new(5) { [_1, _2] }.value
p Thread.new { it }.value
p Thread.start("s") { _1 + "t" }.value
p Thread.fork(2.5) { it * 2 }.value
p Thread.new(Person.new) { _1.own }.value
p Thread.new(Person.new) { it.own }.value
p Thread.new(1, 2, 3, 4, 5, 6, 7, 8, 9) { [_1, _8, _9] }.value

# one Array: whole for `_1` and `it`, taken apart for `_2`
p Thread.new([5, 6]) { _1 }.value
p Thread.new([5, 6]) { it }.value
p Thread.new([5, 6]) { [_1, _2] }.value
p Thread.new(*[5, 6]) { [_1, _2] }.value

# nil, and an argument that is nil in one run
n = [nil].first
p Thread.new(nil) { it }.value
p Thread.new(n) { _1.inspect }.value
def int_or_nil(x) = x > 0 ? x : nil
p [1, -1].map { |x| Thread.new(int_or_nil(x)) { it.nil? }.value }

# a block inside has its own, and a lambda captures the thread's
p Thread.new(5) { [1, 2].map { _1 * 2 } }.value
p Thread.new(5) { l = -> { it }; l.call(3) }.value
p Thread.new(5) { x = _1; [1, 2].map { |y| x + y } }.value
p Thread.new(5) { [1, 2].map { |y| y }.sum + it }.value
p (1..3).map { |i| Thread.new(i) { _1 * 10 } }.map(&:value)

p Fiber.new { _1 }.resume(5)
p Fiber.new { it }.resume(5)
p Fiber.new { [_1, _2] }.resume(5, 6)
p Fiber.new { [_1, _2] }.resume([5, 6])
p Fiber.new { _1 }.resume([5, 6])
p Fiber.new { _1.own }.resume(Person.new)
p Fiber.new { it }.resume
f = Fiber.new { x = Fiber.yield(it + 1); [it, x] }
p f.resume(5), f.resume(7)
