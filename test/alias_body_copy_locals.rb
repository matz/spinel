# an alias keeps the parent's body where a subclass overrides the method: the
# copy that the alias names has the body's locals
class Stack
  def initialize = @h = [1, 2, 3]

  def pop
    q = @h
    q.first
  end
  alias shift pop

  def take(count = 1, from_end: false)
    q = @h
    picked = []
    count.times { |i| picked << (from_end ? q[-1 - i] : q[i]) }
    picked
  end
  alias grab take
end

class Loud < Stack
  def pop = [:loud, super]
  def take(count = 1, from_end: false) = [:loud, super]
end

p Loud.new.shift
p Loud.new.pop
p Stack.new.shift
p Loud.new.grab
p Loud.new.grab(2, from_end: true)
p Loud.new.take(2)
