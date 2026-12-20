# A different receiver accepts any count, so << needs runtime dispatch.
class Bag
  def <<(*items) = items
end

def visit(a)
  yield a
end

def append(a, values)
  a.<<(*values)
rescue ArgumentError => error
  p error.message
  a
end

xs = []
p append(xs, [1, 2])
p append(xs, [3])
p append(xs, [])
p append(Bag.new, [4, 5])
begin
  visit(xs) { |a| a.<<() }
rescue ArgumentError => error
  p error.message
end
begin
  visit(xs) { |a| a.<<(6, 7) }
rescue ArgumentError => error
  p error.message
end
p visit(xs) { |a| a.push(8, 9).append(10, 11) }
