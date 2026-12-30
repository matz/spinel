# Integer arrays, some with a nil among their elements: max, min, minmax and sort raise where a nil meets a number, as
# <=> answers nil there. They ordered the arrays by the nil's empty slot.
def pair(a, b) = [a, b]
none = ARGV.size > 90 ? 7 : nil

def try = (p yield) rescue puts("#{$!.class}: #{$!.message}")

rows = [pair(none, 1), pair(2, none)]
p rows, rows[0] <=> rows[1]
try { rows.max }
try { rows.min }
try { rows.minmax }
try { rows.sort }
try { rows.max(1) }
try { rows.max_by { |r| r } }
try { rows.sort_by { |r| r } }

# a nil beside a nil is equal, and one past the element that decides is not read
even = [pair(none, 3), pair(none, 1), pair(none, 2)]
try { even.sort }
try { even.max }
late = [pair(3, none), pair(1, 5), pair(2, none)]
try { late.sort }
try { late.minmax }
try { [pair(1, none), pair(1, 4)].max }
try { [[2, 1], [1, 9], [2, 0]].sort }

# the program's own <=>, which orders some of them only
class Array
  alias plain_cmp <=>
  def <=>(o) = size == o.size ? nil : size - o.size
end
try { [[1, 2, 3], [4], [5, 6]].sort }
try { [[1, 2], [3, 4]].max }
