# A row of a declared table moved within the table keeps the table typed: read
# from it and put back with <<, insert, unshift or prepend, directly or through
# a local, and swapped through two locals or a multiple assignment. A store at the tail of
# initialize, whose value nothing reads, is no use of the table's either, and a
# move that is a method's last statement, its value, puts back the table's own row.
# Without the rbs parser the annotations are comments and the output is the
# same.
class Columns
  # @rbs @cols: Array[Array[Float]]

  #: () -> void
  def initialize
    @cols = Array.new(0) { [] }
    4.times { |k| @cols << Array.new(2, k * 0.5) }
    @cols << @cols[0]
  end

  #: () -> void
  def shuffle
    r = @cols[0]
    @cols.insert(2, r)
    @cols.unshift(@cols.last)
    @cols.prepend(@cols[1])
    @cols.insert(-2, @cols.last, [7.5])
    a = @cols[1]
    b = @cols[2]
    @cols[1] = b
    @cols[2] = a
    @cols[0], @cols[3] = @cols[3], @cols[0]
    @cols.insert(9, [1.25])
  end

  #: () -> void
  def rotate
    @cols.unshift(@cols.last)
  end

  #: () -> String
  def show
    @cols.map { |c| c.nil? ? "nil" : c.inspect }.join(" ")
  end

  #: () -> Float
  def total
    s = 0.0
    @cols.each { |c| c&.each { |v| s += v } }
    s
  end
end

class Counts
  # @rbs @rows: Array[Array[Integer]]

  #: () -> void
  def initialize
    @rows = [[1, 2], [3]]
  end

  #: () -> Integer
  def go
    x = @rows.last
    x << 5
    @rows.insert(0, x)
    begin
      @rows.insert(-9, [0])
    rescue IndexError => e
      puts e.message
    end
    @rows.unshift(@rows.last, [4])
    @rows.length
  end

  def again
    @rows.insert(1, @rows[0])
  end

  #: () -> void
  def dup_first
    r = @rows[1]
    @rows << r
  end

  #: () -> Integer
  def sum
    s = 0
    @rows.each { |r| r.each { |v| s += v } }
    s
  end
end

c = Columns.new
c.shuffle
c.rotate
puts c.show
puts c.total
n = Counts.new
puts n.go
n.again
n.dup_first
puts n.sum
