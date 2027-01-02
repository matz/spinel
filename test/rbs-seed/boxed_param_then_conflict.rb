# A boxed block parameter before a Float row: the parameter tells no kind,
# but the row after it still contradicts the Array[Array[Integer]] seed,
# and the seed is refused. The Makefile checks the refusal, so this never
# runs.
# spinel: rbs-seed-check
class BpConflictRows
  def initialize
    @rows = []
  end

  def fill(h)
    h.each_value { |x| @rows = [x, [1.5]] }
  end

  def rows = @rows
end
r = BpConflictRows.new
r.fill({ a: [1, 2], b: "x" })
p r.rows
