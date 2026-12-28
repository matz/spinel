# A parameter its callers give Ranges, assigned one whose ends are parameters or the answers of a method

def id1(x) = x
def cond1(rb, n)
  rb = (id1(0)...n) if n > 0
  t = []
  rb.each { |k| t << k }
  t
end
p cond1((1..2), 0), cond1((1..2), 3)

def id2(x) = x
def cond2(rb, a, n)
  rb = (a...n) if n > 0
  t = []
  rb.each { |k| t << k }
  t
end
p cond2((1..2), 1, 0), cond2((1..2), 0, 3)
p cond2((1..2), "a", 0) 

def id5(x) = x
def two(r, s, n)
  r = s if n > 1
  s = (id5(2)..id5(4)) if n > 0
  r = s if n > 2
  [r.to_a, s.to_a]
end
p two(1..2, 3..4, 0), two(1..2, 3..4, 1), two(1..2, 3..4, 3)
def opt(n, rc = (1..3))
  rc = (n..n + 2) if n > 5
  rc.sum
end
p opt(1), opt(6), opt(2, (5..6))
def blk(r) = yield(r)
p(blk(1..3) { |q| q = (id5(5)..id5(6)); q.to_a })
def kw(r: (1..2), n: 0)
  r = (n...n + 2) if n > 0
  r.each { |i| p i }
end
kw; kw(n: 4); kw(r: (8..9))
