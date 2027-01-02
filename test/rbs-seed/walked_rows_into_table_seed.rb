# Rows a method copies by walking a table it is handed, into
# Array[Array[String]], Array[Array[Integer]] and Array[Array[Float]] ivar
# seeds: the block parameter is boxed and tells no element kind, so the
# tables stay boxed rather than the seeds read as contradicted.
# spinel: rbs-seed-run
class WkStrRows
  def initialize
    @rows = []
  end

  def add(row)
    @rows << row
    self
  end

  def copy_rows(xs)
    out = []
    xs.each { |x| out << x }
    out
  end

  def own
    @rows = copy_rows(@rows)
    self
  end

  def rows = @rows
end
class WkIntRows
  def initialize
    @rows = []
  end

  def add(row)
    @rows << row
    self
  end

  def copy_rows(xs)
    out = []
    xs.each { |x| out << x }
    out
  end

  def own
    @rows = copy_rows(@rows)
    self
  end

  def rows = @rows
end
class WkFltRows
  def initialize
    @rows = []
  end

  def add(row)
    @rows << row
    self
  end

  def copy_rows(xs)
    out = []
    xs.each { |x| out << x }
    out
  end

  def own
    @rows = copy_rows(@rows)
    self
  end

  def rows = @rows
end
p WkStrRows.new.add(["a", "b"]).own.add([]).rows
p WkIntRows.new.add([1, 2]).own.add([]).rows
p WkFltRows.new.add([1.5, 2.5]).own.add([]).rows
