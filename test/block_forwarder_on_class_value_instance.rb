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
