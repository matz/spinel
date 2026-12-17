# max(nil) / min(nil) on a receiver of more than one type read the nil as
# no count, as CRuby does; a Range raises TypeError.
b = [3, 1, 2]
b = nil if ARGV.size > 99
p b.max(nil)
p b.min(nil)
c = [3, 1, 2]
c = "s" if ARGV.size > 99
p c.max(nil), c.min(nil)
h = {a: 1, b: 2}
h = 1 if ARGV.size > 99
p h.max(nil)
r = 1..3
r = [1] if ARGV.size > 99
p((r.max(nil) rescue "TypeError"))
n = nil
p c.max(n)
