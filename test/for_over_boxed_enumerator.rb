# A `for` over a value that may be an Enumerator walks it the same way.
# spinel: gc-stress

def w(e)
  for x in e
    p x
    break if x == 2
  end
end
g = Enumerator.new { |y| begin; y << 1; y << 2; y << 3; ensure; puts "closed"; end }
w(g); w([1, 2, 3]); w(1..3); w({a: 1}); w(1..); w("a".."c")
def q(e) = (for x in e; end)
[nil, 5].each { |v| begin; q(v); rescue NoMethodError => x; puts x.message; end }
p q([1]), q(1..2), q({a: 1})

def first(e)
  for x in e do return x end
  :none
end
p first([4].cycle), first([]), first([7, 8]), first({b: 2})
def both(e) = (for a, b in e do p [a, b] end)
both([[1, 2], [3]]); both([5].each_with_index); both({c: 3})
def rd(e)
  n = 0
  for x in e
    n += 1
    redo if n == 1
    p [n, x]
  end
end
rd([1, 2]); rd({a: 1})

def pairs
  return to_enum(:pairs) unless block_given?
  yield 1; yield 2, 3
end
for x in pairs do p x end
for x, y in pairs do p [x, y] end
def z
  [1, 2, 3].each { |i| for x in [i, 9].each do return x if i == 2 end }
end
p z
l = ->(e) { for x in e do p x end }
l.call([4].each)

def upto3(e) = (for q in e; p q; break if q == 3; end)
upto3([1, 2].each); upto3([5]); upto3(Enumerator.new { |y| n = 0; loop { y << (n += 1) } })
