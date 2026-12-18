# spinel: rbs-seed-run
# A row of boxed values (a Hash's mixed values) into an
# Array[Array[Integer]] ivar seed: the row tells no element kind, so the
# table stays boxed rather than the seed read as contradicted.
class BxRows
  def initialize
    @rows = []
    @h = { a: 1, b: "x" }
  end

  def add(k)
    v = @h[k]
    @rows << [v, v]
  end

  def rows = @rows
end
r = BxRows.new
r.add(:a)
r.add(:a)
p r.rows
p r.rows[1][0] + 1
