def ends(a)
  [a.shift, a.pop, a]
end

p ends([1, nil, 3]), ends([]), ends([false])
a = [1, 2, 3, 4]
p a.shift(2), a.pop(1), a
begin
  [].freeze.shift
rescue FrozenError => e
  p e.class, e.backtrace.first.include?("shift")
end
begin
  [1].freeze.pop
rescue FrozenError => e
  p e.class, e.backtrace.first.include?("pop")
end

class Stack < Array
  def shift = :front
end
p ends(Stack[1, 2])
b = [3, 4]
def b.pop = :back
p ends(b)
class Array
  def pop = :pop
  def shift = :shift
end
p ends([5, 6])
