# A method that hands its block to instance_exec or instance_eval, called on
# an instance made through a class value: the method itself runs there, its
# self is the instance, and it answers each call's own block value.
def give(v) = yield(v)
class Cell
  def initialize = (@n = 7)
  def tap_it(*a, &b) = instance_exec(*a, &b)
  def ev(&b)
    r = instance_eval(&b)
    r
  end
  def early(f, &b)
    return instance_exec(4, &b) if f
    nil
  end
end
p Cell.new.tap_it { @n * 2 }
c = give(Cell) { |v| v }.new
p c.tap_it { (zz rescue $!.message) }
p c.tap_it { "str" }
p c.tap_it(2) { |x| [@n, x, 1.5] }
p c.tap_it { nil }
p c.tap_it { @n > 3 }
p c&.tap_it { :sym }

p Cell.new.ev { @n * 2 }
p c.ev { @n.to_s }
p c.ev { @n / 2.0 }

p Cell.new.early(true) { |x| x * @n }
p c.early(true) { |x| [x] }
p c.early(false) { |x| [x] }

k = [Cell, 1][0]
begin
  k.new.tap_it { raise "in" }
rescue => e
  p e.message
end
m = :tap_it
p k.new.send(m) { @n - 1 }
twice = proc { @n * 2 }
p k.new.tap_it(&twice)

# The call that runs the block is itself the receiver of a call of the method.
class Chained
  attr_reader :n

  def initialize(n) = @n = n

  def f(stop = false, &b)
    return n if stop
    instance_exec(&b).f(true) { 2 }
  end

  def g(&b) = instance_exec(&b).h { Chained.new(n + 1) }

  def h(&b)
    r = instance_exec(&b)
    return r.g { 7 } if n > 100
    r
  end
end

p Chained.new(1).f { Chained.new(n + 4) }
p Chained.new(1).g { Chained.new(n + 4) }.n
[Chained.new(3), nil].each { |c| p c.f { Chained.new(n * 2) } if c }
