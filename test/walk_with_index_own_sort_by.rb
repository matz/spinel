# A program's own sort_by is called without the with_index block, which it
# would ignore; a builtin's in the same program still takes it.
class Own
  def sort_by = [7, 8].each
end
a = [3, 1, 2]
p Own.new.sort_by.with_index { |x| break :done }
p Own.new.sort_by.with_index(1) { break :none }
p Own.new.sort_by.with_index { |x, i| break [x, i] if i > 0 }
p a.sort_by.with_index { |x| -x }
p a.sort_by.with_index(1) { |x| break x if x == 1; x }
p a.sort_by.with_index(1.5) { |x| -x }
p a.sort_by.with_index { |x, i| -i }
p a.sort_by.with_index { |x, i| break [x, i] if i > 0; x }
p a.sort_by.each_with_index { |x, i| i > 1 ? 0 : x }
