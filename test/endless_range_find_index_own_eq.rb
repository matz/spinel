# find_index(v) on an endless Range held as any object, in a program with
# its own == on a builtin class
class Float
  def ==(o) = o.is_a?(Integer) ? to_i == o : equal?(o)
end
p [1.., "z"][0].find_index(7)
p [1.., "z"][0].find_index(7.0)
p [[1, 2.5, 3], "z"][0].find_index(2)
p [(1..9), "z"][0].find_index(4)
