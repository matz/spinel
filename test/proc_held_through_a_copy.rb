# A proc a constant or a variable holds, copied to another name and passed on:
# what the method yields it is any value, not an Integer
class Taker
  def one(a) = yield(a)
  def two = [yield("s"), yield([1, 2.5])]
end
A = proc { |x| x }
v = A
p Taker.new.one("hello", &v)

B = ->(x) { [x] }
u = B
w = u
p Taker.new.two(&w)

class Holder
  HELD = proc { |x| [x, x] }
  def initialize = @held = HELD
  def run
    mine = @held
    Taker.new.one(:sym, &mine)
  end
end
p Holder.new.run

C = proc { |x| x }
%i[one].each { |n| p Taker.new.send(n, 1.5, &C) }
D = ->(x) { x }
%i[two].each { |n| p Taker.new.public_send(n, &D) }
