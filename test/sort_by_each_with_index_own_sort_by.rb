# sort_by.each_with_index { } on a builtin whose type is only known late, in a
# program with a sort_by of its own
class Bag
  include Enumerable
  def each
    yield 2
    yield 1
  end
end

class Own
  def sort_by = "own"
end

def list(on) = on ? [3, 1, 2] : nil
def table(on) = on ? {b: 1, a: 2} : nil

p list(true).sort_by.each_with_index { |x, i| x }
p list(true).sort_by.each_with_index { |x, i| -i }
p list(true)&.sort_by&.each_with_index { |x, i| x }
p list(false)&.sort_by&.each_with_index { |x, i| x }
p table(true)&.sort_by&.each_with_index { |(k, v), i| k }
p table(false)&.sort_by&.each_with_index { |(k, v), i| k }

p [3, 1, 2].sort_by.each_with_index { |x, i| x }
p (1..3).sort_by.each_with_index { |x, i| -x }
p Bag.new.sort_by.each_with_index { |x, i| x }
p list(true)&.sort_by&.with_index { |x, i| x }
p list(true).sort_by.each_with_index { |x, i| break i }
p Own.new.sort_by
