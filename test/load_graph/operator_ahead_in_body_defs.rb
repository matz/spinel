class Kind
  A = new
  B = new
  p [A].include?(B), A === B, [A, B].index(B), [A] == [B], (case A when B then 1 else 2 end), [A, B].uniq.size, 1 == A
  def ==(o) = true
  p [A].include?(B), A === B, [A, B].index(B), [A] == [B], (case A when B then 1 else 2 end), [A, B].uniq.size, 1 == A
end
class Quiet
  include Enumerable
  LIMIT = 3
  attr_reader :n
  alias size2 object_id
  def each = yield(1)
  def ==(o) = o.is_a?(Quiet)
end
