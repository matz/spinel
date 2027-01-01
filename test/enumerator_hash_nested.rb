def insert_after_take(h, e)
  p e.take(1)
  h[:c] = 3
  p h[:c]
rescue RuntimeError => ex
  p ex.message
end
h = {a: 1, b: 2}
insert_after_take(h, h.each.chain([]))
h = {a: 1, b: 2}
insert_after_take(h, h.each.to_enum)
h = {a: 1, b: 2}
insert_after_take(h, Enumerator.product(h.each))

# Both factors must be released, in reverse order.
left = {a: 1}
right = {b: 2}
p Enumerator.product(left.each, right.each).take(1)
left[:c] = 3
right[:d] = 4
p [left, right]
