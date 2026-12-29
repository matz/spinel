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

# a constant written by its path
module Mod; end
Mod::A = proc { |x| x }
def give(x) = yield(x)
held = Mod::A
p give("hello", &held), give("hello", &Mod::A)
module Mod; module In; end; end
Mod::In::F = ->(x) { x }
Mod::In::G = Mod::In::F
def run(callable, x) = callable.call(x)
p run(Mod::In::G, [1, 2])

# a name copied to itself, and one ivar through another and back
class Holder
  def initialize
    @one = proc { |x| x }
    @two = @one
    @one = @two
  end
  def go(x) = hand(x, &@two)
  def hand(x) = yield(x)
end
p Holder.new.go("s")
