# A row of boxed values before an Integer row and a Float row: the boxed
# row tells no kind, but the two rows after it still contradict the
# Array[Array[Integer]] seed, and the seed is refused. The Makefile checks
# the refusal, so this never runs.
# spinel: rbs-seed-check
class BxConflictRows
  def initialize
    @h = { a: 1, b: "x" }
    v = @h[:a]
    @rows = [[v, v], [1, 2], [1.0]]
  end

  def rows = @rows
end
p BxConflictRows.new.rows
