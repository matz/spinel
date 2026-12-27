# `def Array.m` reopens nothing for an instance: rows pushed from Array.new
# keep their element type.
def Array.build(n) = [n]

class Grid
  def initialize(rows, width)
    @rows = []
    rows.times { |r| @rows << Array.new(width) { |c| r * width + c } }
  end

  def sum
    total = 0
    r = 0
    while r < @rows.length
      row = @rows[r]
      c = 0
      while c < row.length
        total += row[c]
        c += 1
      end
      r += 1
    end
    total
  end
end

p Array.build(3), Grid.new(4, 5).sum
