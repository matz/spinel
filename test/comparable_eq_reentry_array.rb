# spinel: share
# An == whose <=> asks it again, met while Arrays are compared by a <=> the
# program defines: the outermost == answers false, and the compare of the
# Arrays goes on.
class Array
  def <=>(o)
    each_with_index { |v, i| return v <=> o[i] if v != o[i] }
    0
  end
end

class Value
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o)
    return 0 if self == o
    @n <=> o.n
  end
end

rows = [[Value.new(3), Value.new(1)], [Value.new(1), Value.new(2)], [Value.new(1), Value.new(1)]]
p rows.sort.map { |r| r.map(&:n) }, rows.max.map(&:n), rows.min.map(&:n)

mixed = [[Value.new(1)], [Value.new(1)], [Value.new(2)], 5]
p mixed[0] <=> mixed[1], mixed[0] <=> mixed[2], mixed[2] <=> mixed[0]
p Value.new(1) == Value.new(1), Value.new(1) != Value.new(1)
