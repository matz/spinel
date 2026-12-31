# An Array that a method hands on inside another container is the same Array: a store through the answer that
# changes its kind of element reaches the literal it was built as.

def case1
  d = [1]
  v = Array([d])
  v[0] << "s"
  p d
end
case1

def case2
  d = [1]
  v = [d].chunk_while { true }.to_a[0]
  v[0] << "s"
  p d
end
case2

def case3
  d = [1]
  v = [d].combination(1).to_a[0]
  v[0] << "s"
  p d
end
case3

def case4
  d = [1]
  v = [d].each_slice(1).to_a[0]
  v[0] << "s"
  p d
end
case4

def case5
  d = [1]
  v = [d].each.to_a
  v[0] << "s"
  p d
end
case5

def case6
  d = [1]
  v = [d].flatten(0)
  v[0] << "s"
  p d
end
case6

def case7
  d = [1]
  v = [[[d]]].flatten(1)[0]
  v[0] << "s"
  p d
end
case7

def case8
  d = [1]
  v = [[d]].inject(:+)
  v[0] << "s"
  p d
end
case8

def case9
  d = [1]
  v = [d].lazy.to_a
  v[0] << "s"
  p d
end
case9

def case10
  d = [1]
  v = [d].permutation(1).to_a[0]
  v[0] << "s"
  p d
end
case10

def case11
  d = [1]
  v = [d].product([1])[0]
  v[0] << "s"
  p d
end
case11

def case12
  d = [1]
  v = [[d]].sum([])
  v[0] << "s"
  p d
end
case12

def case13
  d = [1]
  v = [[d]].transpose[0]
  v[0] << "s"
  p d
end
case13

def case14
  d = [1]
  v = { a: [d] }.transform_values(&:first)
  v[:a] << "s"
  p d
end
case14

def case15
  d = [1]
  v = [{ a: d }.min_by { |k, v| k }].to_h
  v[:a] << "s"
  p d
end
case15

def case16
  d = [1]
  v = { a: d }.to_h { |k, v| [k, v] }
  v[:a] << "s"
  p d
end
case16

def collect17(rows) = rows.each_with_object([]) { |r, m| m << r }
def case17
  d = [1]
  r = collect17([d])
  r[0] << "s"
  p d
end
case17

def case18
  d = [1]
  r = [d].each_with_object([]) { |r, m| m << r }
  r[0] << "s"
  p d
end
case18

def col19(rows) = rows.map { |r| r }
def case19
  d = [1]
  r = col19([d])
  r[0] << "s"
  p d
end
case19

def case20
  x = [2]
  h = [x].each_with_object({}) { |v, h| h[:k] = v }
  h[:k] << :sym
  p x
end
case20

def case21
  d = [1]
  g = [d].each_slice(2).map { |a| a }
  g[0][0] << "x"
  p d
end
case21

def group22(rows) = rows.each_slice(2).map { |a| a }
def case22
  d = [1]
  g = group22([d])
  g[0][0] << "x"
  p d
end
case22

def case23
  d = [1]
  s = [d].inject([]) { |m, r| m + [r] }
  s[0] << nil
  p d
end
case23

def case24
  d = [1]
  s = [d].inject([]) { |m, r| m << r }
  s[0] << nil
  p d
end
case24

def grp25(rows) = rows.each_slice(2).to_a
def case25
  d = [1]
  g = grp25([d])
  g[0][0] << "x"
  p d
end
case25

def tr26(rows) = rows.transpose
def case26
  d = [1]
  g = tr26([[d]])
  g[0][0] << "x"
  p d
end
case26

def fl27(rows) = rows.flatten(1)
def case27
  d = [1]
  g = fl27([[d]])
  g[0] << "x"
  p d
end
case27

def case28
  d = [1]
  h = { a: [d] }.transform_values(&:first)
  h[:a] << "x"
  p d
end
case28

def case29
  d = [1]
  h = { a: [d] }.transform_values { |x| x.first }
  h[:a] << "x"
  p d
end
case29

def case30
  d = [1]
  h = [[d]].map { |x| x.first }
  h[0] << "x"
  p d
end
case30

def case31
  d = [1]
  h = [[d]].map(&:first)
  h[0] << "x"
  p d
end
case31

def case32
  d = [1]
  h = { a: [d] }.transform_values { |x| x[0] }
  h[:a] << "x"
  p d
end
case32

def case33
  d = [1]
  i = { a: [d] }
  h = i.transform_values { |x| x[0] }
  h[:a] << "x"
  p d
end
case33

def case34
  d = [1]
  h = { a: d }.transform_values { |x| x }
  h[:a] << "x"
  p d
end
case34

def case35
  d = [1]
  { a: [d] }.each_value { |x| x[0] << "x" }
  p d
end
case35

def case36
  d = [1]
  { a: [d] }.each { |k, x| x[0] << "x" }
  p d
end
case36

def case37
  d = [1]
  g = [d].each_slice(2).to_a.map { |a| a }
  g[0][0] << "x"
  p d
end
case37

def case38
  d = [1]
  g = [[d]].map { |a| a }
  g[0][0] << "x"
  p d
end
case38

def case39
  d = [1]
  [d].each_slice(2) { |a| a[0] << "x" }
  p d
end
case39

def case40
  d = [1]
  h = {}
  [d].each { |v| h[:k] = v }
  h[:k] << :sym
  p d
end
case40

def case41
  d = [1]
  h = [d].each_with_object({}) { |v, m| m[:k] = v }
  h[:k] << :sym
  p d
end
case41

def case42
  d = [1]
  h = [d].to_h { |v| [:k, v] }
  h[:k] << :sym
  p d
end
case42

def case43
  d = [1]
  h = [d].each_with_object({}) { |v, m| m[:k] = v }
  k = h[:k]
  k << :sym
  p d
end
case43

def case44
  d = [1]
  h = {}
  h2 = [d].each_with_object(h) { |v, m| m[:k] = v }
  h2[:k] << :sym
  p d
end
case44

def case45
  a = [[1]]
  b = a
  5.times { b = b.each_slice(1).to_a.flatten(1); a = b.map { |x| x } }
  b[0] << :z
  p a, b
end
case45

def case46
  d = [1, 2]
  v = [d].flatten
  v << "s"
  p d, v
end
case46

def case47
  d = [1]
  v = [d].map(&:dup)
  v[0] << "s"
  p d, v
end
case47

def case48
  d = [1]
  v = [[d]].sum([[2]])
  v[1] << "s"
  p d, v
end
case48

def case49
  h = { a: [[1], [2]] }
  i = h.transform_values(&:last)
  i[:a] << nil
  p h, i
end
case49

def case50
  d = [1.5]
  v = [d, [2.5]].each_cons(2).to_a
  v[0][0] << 1
  p d, v
end
case50

def pick51(rows) = rows.each_with_object({}) { |r, h| h[r.size] = r }
def case51
  a = [1]
  h = pick51([a, [1, 2]])
  h[1] << "x"
  p a, h
end
case51

def case52
  d = [1]
  v = [d].lazy.select { |x| x.any? }.map { |x| x }.first(1)
  v[0] << "s"
  p d
end
case52

def case53
  x = [[[[1]]]]
  y = x.flatten(2)
  y[0] << :a
  p x, y
end
case53

def case54
  a = [1]
  b = [2]
  [a, b].each_slice(2) { |x, y| y << "q" }
  p a, b
end
case54

def case55
  a = [1]
  b = [2]
  [a, b].combination(2).each { |x, y| x << :q }
  p a, b
end
case55

def case56
  a = [1]
  [a].each_with_object("s") { |r, s| r << s }
  p a
end
case56

def case57
  a = [1]
  r = [a].reduce(:+)
  r << 2
  p a, r
end
case57

def case58
  a = [1]
  r = [[a], [[2]]].reduce([], :concat)
  r[0] << nil
  p a, r
end
case58

def case59
  h = { a: [1] }
  b = h.min_by { |k, v| v.size }
  b[1] << "s"
  p h
end
case59

def group60(rows) = rows.each_slice(2).map { |a| a }
def case60
  a = [1]; b = [2]; c = [3]
  g = group60([a, b, c])
  g[0][1] << "x"
  p b, g
  s = [a, b].inject([]) { |m, r| m + [r] }
  s[0] << nil
  p a
end
case60
