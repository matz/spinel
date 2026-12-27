# A module included in a block at the top level gives nil its methods too, so
# `k * 8` may return for a nil k: an operator proves nothing here.
module Zeroes
  def *(other) = 0
end
1.times { include Zeroes }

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
