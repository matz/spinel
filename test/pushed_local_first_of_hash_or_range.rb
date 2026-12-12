# A local an Array push holds as evidence, which a Hash or a Range also
# reaches: its first and last are each class's own, not an Array's [0]
def head(items)
  list = items.dup
  list.push(:end) if list.is_a?(Array)
  list.first
end
p head([1, 2])
p head({a: 1, b: 2})
p head(1..3)

def tail(items)
  list = items
  list << :end if list.is_a?(Array)
  list.last
end
p tail([1, 2])
p tail(1..3)
