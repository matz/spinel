# A store into a row that a map's or an Array.new's block built: where the
# row is a new Array a call answers, and the store puts in an element of
# another kind, the row is built as the general Array.

b = [[1], [2]].map { |r| r.map { |x| x + 1 } }
b[0] << "s"
p b

b = [1, 2].map { |i| [3, 4].select { |x| x > i } }
b.each { |r| r << :s }
p b

b = [1, 2].map { |i| [3.5, 1.5].sort }
b.first.push(nil, "s")
p b

b = [1, 2].map { |i| "ab".bytes }
b[1][0] = "s"
p b

b = 2.times.map { |i| (1..3).map { |x| x * i } }
b.last.unshift([])
p b

# the row in a local of the block
b = [1, 2].map { |i| q = [3, 4].map { |x| x * i }; q }
b[0] << "s"
p b

# in a method, and out of it
def rows(a) = a.map { |r| r.sort }
b = rows([[2, 1], [3]])
b[0] << "s"
p b
def chain(a) = a.map { |r| r.sort }.map { |r| r << "s" }
p chain([[2, 1], [3]])

# the table in an ivar, and an Array.new's block
class Board
  attr_reader :rows
  def initialize(n) = @rows = Array.new(n) { |i| [3, 4].map { |x| x + i } }
  def mark = @rows[0][1] = "s"
end
o = Board.new(2)
o.mark
p o.rows

# a copy of the table holds the same rows
T = [[1], [2]]
b = T.map { |r| r.map { |x| x } }
c = b.dup
c[0] << "s"
d = b.to_a.clone
d[1] << "t"
p b, c, d

# a store that fits leaves the rows as they are
b = [[1], [2]].map { |r| r.map { |x| x + 1 } }
b[0] << 7
p b

# a row a next leaves the block with
b = [1, 2].map { |i| next "ab".bytes if i == 1; "cd".bytes }
b[0] << "s"
p b
b = (1..3).map { |i| next if i == 2; next(i == 1 ? "ab".bytes : [1.5].sort) if i != 3; [3] }
b[0] << "s"
p b
b = Array.new(2) { |i| next [3, 4] if i == 1; [5].map { |x| x } }
b[1] << "s"
p b

# more rows than a short list holds, and a next whose value leaves the method
def many(a)
  b = a.map do |r|
    i = r.size - 1
    next [5] if i == 1
    case i
    when 0 then [0]
    when 20 then [20]
    when 21 then [21]
    when 22 then [22]
    when 23 then [23]
    when 24 then [24]
    when 25 then [25]
    when 26 then [26]
    when 27 then [27]
    when 28 then [28]
    when 29 then [29]
    when 30 then [30]
    when 31 then [31]
    when 32 then [32]
    when 33 then [33]
    else [0]
    end
  end
  b[0] << :s
  b[1] << "t"
  b
end
p many([[1], [2, 2], [3, 3, 3]])
def leave(a)
  b = a.map { |r| next(r.size > 1 ? [4] : (return 1, 2)) if r.size > 1; [r.size] }
  b[0] << :s
  b
end
p leave([[1], [2, 3]])
# a next of a splat beside the others
def splat(a, x)
  b = a.map do |i|
    next *x if i == 2
    next "ab".bytes if i == 1
    [3]
  end
  b[0] << "s"
  b[2] << nil
  b
end
p splat([1, 2, 3], [7, 8])
b = Array.new(3) { |i| next "ab".bytes if i == 0; next *[1, 2] if i == 1; [3] }
b[0] << :s
p b
# a return of several values in an arm beside rows
def leave_arm(a)
  b = a.map { |r| r.size < 2 ? r.sort : r.size < 3 ? [5] : (return 1, 2) }
  b[0] << "s"
  b
end
p leave_arm([[1], [3, 2]]), leave_arm([[1, 2, 3]])
def leave_next(a)
  b = a.map do |r|
    next(r.size < 2 ? r.sort : r.size < 3 ? [5] : (return *r)) if r.size != 4
    [0]
  end
  b[0] << "s"
  b
end
p leave_next([[3], [1, 2]]), leave_next([[1, 2, 3]])
# a next of several values beside a row of the parameter's
def several(a)
  b = a.map do |r|
    next 8, 9 if r.size == 3
    next *r if r.size == 2
    next r.sort if r.size == 1
    [0]
  end
  b[0] << "s"
  b[2] << :t
  b
end
p several([[1], [2, 3], [4, 5, 6]])
