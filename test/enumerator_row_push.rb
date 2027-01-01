# A row that an Enumerator hands its block, or that such a call answers, is the Array it was built as: a push of
# another kind reaches it.

def case1
  a = [1]
  [a].each.with_index { |r, i| r << "s" }
  p a
end
case1

def case2
  a = [1]
  [a].each_with_index { |r, i| r << "s" }
  p a
end
case2

def case3
  a = [1]
  [a].map.with_index { |r, i| r << "s" }
  p a
end
case3

def case4
  a = [1]
  [a].each.with_index(1) { |r, i| r << "s" }
  p a
end
case4

def case5
  a = [1]
  [a].each_slice(2).with_index { |r, i| r[0] << "s" }
  p a
end
case5

def case6
  a = [1]
  v = [a].map.with_index { |r, i| r }
  v[0] << "s"
  p a
end
case6

def case7
  a = [1]
  v = [a].each_with_index.map { |r, i| r }
  v[0] << "s"
  p a
end
case7

def case8
  a = [1]
  [a].each_with_index.to_a[0][0] << "s"
  p a
end
case8

def case9
  a = [1]
  [a].select.with_index { |r, i| i == 0 }[0] << "s"
  p a
end
case9

def case10
  a = [1]
  h = { k: a }
  h.each.with_index { |(k, v), i| v << "s" }
  p a
end
case10

def case11
  a = [1]
  h = { k: a }
  h.each_with_index { |(k, v), i| v << "s" }
  p a
end
case11

def case12
  a = [1]
  [a].each_cons(1).with_index { |(x), i| x << "s" }
  p a
end
case12

def case13
  a = [1]
  [a].reverse_each.with_index { |r, i| r << "s" }
  p a
end
case13

def case14
  a = [1]
  [[a]].each.with_index { |r, i| r[0] << "s" }
  p a
end
case14

def case15
  a = [1]
  [a].each_with_index.select { |r, i| i == 0 }.each { |r, i| r << "s" }
  p a
end
case15

def go16(rows) = rows.each.with_index { |r, i| r << "s" }
def case16
  a = [1]
  go16([a])
  p a
end
case16

def case17
  a = [1]
  b = [2]
  v = [a, b].reject.with_index { |r, i| i == 0 }
  v[0] << "s"
  p a, b
  w = [a, b].sort_by.with_index { |r, i| -i }
  w[0] << :z
  p a, b
  [a, b].each_with_index.to_a.map { |pair| pair[0] }[0] << nil
  p a
  [a, b].each_with_index.to_a.each { |r, i| r << i.to_f }
  p a, b
end
case17

def case18
  a = [1]
  [a].each_with_index.each { |r| r << "s" }
  p a
end
case18

def case19
  b = [1]
  [b].each_with_index.map { |r| r }[0] << "s"
  p b
end
case19

def case20
  e = [1]
  [e].each_with_index.find { |r, i| r << nil }
  p e
end
case20

def case21
  f = [1]
  [f].each_with_index.flat_map { |r| r << 2.5; r }
  p f
end
case21

def case22
  a = [1]
  [a].each_slice(2).with_index { |r, i| r[0] << "k" }
  p a
end
case22

def case23
  [1, 2, 3].reverse_each.with_index { |x, i| p x + i }
  [1, 2, 3].each_slice(2).with_index { |r, i| p r.sum + i }
  ["a", "b"].reverse_each.with_index(1) { |s, i| puts s * i }
  [1, "a", nil].reverse_each.with_index { |x, i| p x, i }
  [[1, 2], [3, 4]].each_slice(1).with_index { |((a, b)), i| p a + b + i }
  [[1, 2], [3, 4]].reverse_each.with_index { |(a, b), i| p a * b - i }
  p [[1], ["a"]].each_cons(2).with_index.map { |r, i| [r.size, i] }
  p [3, "b", 1].select.with_index { |x, i| i > 0 }
  p [[2, 1], [1, 2]].sort_by.with_index { |r, i| -i }
end
case23
