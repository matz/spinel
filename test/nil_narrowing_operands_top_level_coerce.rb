# A top-level coerce is a method of nil too, so `3 + k` may return for a nil k:
# an operator proves nothing here, whether or not the program reopens Integer.
def coerce(other) = [other, 2]

class Integer
  def double = self + self
end

def pick(order, count, min)
  columns = []
  i = 0
  while i < count
    k = order[i]
    columns << k if k >= min
    i += 1
  end
  columns
end

def fill(counts, cells, columns, rows, width)
  rows.times do |r|
    row = r * width
    columns.each { |k| counts[k * 8 + cells[row + k]] += 1 }
  end
end

cells = Array.new(40) { |i| (i * 7) % 8 }
counts = Array.new(32, 0)
fill(counts, cells, pick([3, 0, 2, 1], 4, 1), 10, 4)
p counts
