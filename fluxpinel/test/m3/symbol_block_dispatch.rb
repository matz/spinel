class Row < Array
  def size = :row
end
rows = [[1], [2, 3], Row.new, []]
size = :size.to_proc
p rows.map(&:size), size.call(rows[1])
p [1, 2, 3].reduce(&:+)
p :[].to_proc.call([:a, :b], 1)

def rows_total(rows) = rows.map(&:length)
p rows_total(rows)
single = rows[0]
def single.length = :single
p rows_total(rows)

class Array
  def size = block_given? ? yield : :own
end
p rows.map(&:size), size.call(rows[1]) { :block }
