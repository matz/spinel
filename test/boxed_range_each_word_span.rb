# spinel: int64
# A boxed Integer Range holding 2**63 members or more walks them: its
# length, last - first + 1, wrapped negative and the walk took none.
def box(x) = x
box("s")
def walk(r)
  a = []
  r.each { |i| a << i; break if a.size > 2 }
  a
end
p walk(box(0..9223372036854775807))
p walk(box(-9223372036854775808..9223372036854775807))
p walk(box(-1..9223372036854775807))
p walk(box(9223372036854775805..9223372036854775807))
p walk(box(1..2))
p walk(box(3..1))
