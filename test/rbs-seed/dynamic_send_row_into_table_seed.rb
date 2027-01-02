# A row that a send by a run-time name answered, or may have, put into an
# Array[Array[String]] ivar seed: its facts hold an OpenStruct and every class
# of the program, which is no row of another kind. The table stays boxed
# rather than the seed read as contradicted.
# spinel: rbs-seed-run
class DsrLeaf; end
class DsrTwig; end
class DsrWrap
  def initialize(rows) = @rows = rows
  def map(&b) = send("map_#{@rows.size > 9 ? :none : :all}", &b)
  def map_none = DsrLeaf.new
  def map_all(&b) = @rows.map(&b)
end
class DsrRows
  def initialize
    @rows = []
  end

  def put(cols)
    @rows << cols.map { |c| c }
    self
  end

  def put_first(cols)
    both = [cols, cols]
    @rows << both[0]
    self
  end

  def rows = @rows
end
def dsr_row = ["a", "b"]
def dsr_leaf = DsrLeaf.new
def dsr_twig = DsrTwig.new
def dsr_make(k) = send("dsr_#{k}")
p dsr_make("leaf").class, dsr_make("twig").class
p DsrRows.new.put(dsr_make("row")).put(["c"]).rows
p DsrRows.new.put_first(dsr_make("row")).put([]).rows
p DsrWrap.new([1]).map { |x| x + 1 }
