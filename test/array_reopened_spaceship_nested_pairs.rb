# A reopened Array#<=> that compares other Arrays inside it asks itself for
# those pairs too; only the same pair met again compares as the builtin.
class Array
  def <=>(o)
    return nil unless o.is_a?(Array)
    return o.size <=> size if empty? || o.empty?
    self[1..] <=> o[1..]
  end
end
p [[1], [2, 2, 2], [3, 3]].sort, ([1] <=> [1, 2])
p([1] <=> {a: 1})
