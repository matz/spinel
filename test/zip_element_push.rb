# An Array that zip, group_by or partition hands on is the caller's own: it
# takes a pushed value of another kind than its elements.
def by_index
  a = [1]
  b = [2]
  z = [:k].zip([a], [b])
  z[0][1] << "s"
  z.first[2] << :t
  p a, b
end
by_index

def receiver
  a = [1]
  [a].zip([:x])[0][0] << "s"
  p a
end
receiver

def over_rows
  a = [1]
  b = [2]
  rows = [a, b]
  z = [:k, :l].zip(rows)
  z.each { |k, r| r << k }
  p a, b, rows
end
over_rows

def with_block
  a = [1]
  [:k].zip([a]) { |k, r| r << k }
  p a
end
with_block

def to_hash
  a = [1]
  h = [:k].zip([a]).to_h
  h[:k] << "s"
  p a
end
to_hash

def grouped
  a = [1]
  b = [2, 3]
  g = [a, b].group_by(&:size)
  g[1][0] << "s"
  [a, b].group_by { |r| r.size }.each { |n, rows| rows.each { |r| r << n.to_s } }
  p a, b
end
grouped

def parted
  a = [1]
  b = [2, 3]
  big, small = [a, b].partition { |r| r.size > 1 }
  big[0] << "s"
  small[0] << :t
  p a, b
end
parted

def taken_apart
  a = [1]
  b = [2]
  x, y = [:p, :q].zip([a, b])
  x[1] << 2.5
  y.last << nil
  p a, b
end
taken_apart

class Table
  attr_reader :rows

  def initialize(rows) = @rows = rows

  def mark(keys)
    keys.zip(@rows).each { |k, r| r << k }
    self
  end
end
p Table.new([[1], [2]]).mark([:x, "y"]).rows

# nested in what is iterated
def nested
  a = [1]
  b = [2]
  { x: [a], y: [b] }.each { |k, rows| rows.each { |r| r << k } }
  p a, b
end
nested

# rows of one kind
rows = [[3, 1], [2, 5], [9, 9]]
g = rows.group_by { |r| r.sum.even? }
p g, g[true][0][1] + 1
x, y = rows.partition { |r| r[0] > 2 }
p x, y, x.map(&:sum)
rows.zip([1, 2, 3]) { |r, n| r[0] += n }
p rows, %w[x y].zip([1, 2]).to_h
