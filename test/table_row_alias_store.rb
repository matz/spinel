# A row of a nested Array of numbers, taken by a local and stored into through
# another name of it: the store reaches the row.
def push
  rows = [[1, 2], [3]]
  r = rows[0]
  q = r
  q << "s"
  p rows, r, q
end
push
def index
  rows = [[1, 2], [3]]
  r = rows.last
  q = r
  q[0] = :z
  p rows
end
index
def float
  rows = [[1.5, 2.5], [3.5]]
  r = rows.first
  q = r
  q.push("s")
  q.unshift(nil)
  p rows
end
float
def float_into_int
  rows = [[1, 2], [3]]
  r = rows[1]
  q = r
  q << 2.5
  p rows
end
float_into_int
def concat
  rows = [[1, 2], [3]]
  r = rows[1]
  q = r
  q.concat(["a", nil])
  p rows
end
concat
def far
  rows = [[1, 2], [3]]
  a = rows[0]
  b = a
  c = b
  c << "far"
  p rows
end
far
# in a block, and through what an `||`, a conditional or parentheses answers
def in_block
  rows = [[1, 2], [3]]
  r = rows[0]
  q = r
  2.times { |i| q << i.to_s }
  p rows
end
in_block
def either(i)
  rows = [[1, 2], [3]]
  q = rows[i] || []
  q << "or"
  p rows
end
either(0)
either(5)
def either_named
  rows = [[1.5], [2.5]]
  r = rows[1]
  q = r || []
  q << "or"
  p rows
end
either_named
def cond(f)
  rows = [[1, 2], [3]]
  r = rows[0]
  q = if f then r else rows[1] end
  q << :if
  s = (r)
  s << nil
  p rows
end
cond(true)
cond(false)
# a store of the row's own kind
def same
  rows = [[1, 2], [3]]
  r = rows[0]
  q = r
  q << 9
  q[0] += 1
  p rows, rows[0].sum
end
same
# through nine conditionals
deep = [[1, 2], [3]]
on = deep.size > 1
from = deep[0]
through = if on then if on then if on then if on then if on then if on then if on then if on then if on then from end end end end end end end end end
through << "deep"
p deep
# through names written again and again
many = [[1, 2], [3]]
one = many[0]
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
two = one
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
three = two
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four = three
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
four.length
p four.length
p many
# a row only looked at, or thrown away, on the way to a name's value
seen = [[1, 2], [3]]
gone = if on then seen[0]; [] else [] end
gone << "gone"
asked = if seen[0] then [] else [1.5] end
asked << "asked"
both = seen[1] && []
both << "both"
p seen, gone, asked, both
