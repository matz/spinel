class Node
  attr_accessor :v, :nxt
  def initialize(v, nxt)
    @v = v
    @nxt = nxt
  end
end
def mk(v, n)
  Node.new(v, n)
end
def first(a, b) = a
def flag(f, n) = f ? n : nil
def nil_and_new(n) = flag(n.nil?, mk(1, nil))
def keep(n, k)
  a = mk(k, n)
  b = mk(k + 1, a)
  c = first(a, mk(k + 2, b))
  k > 3 ? b : c
end
def held(n)
  first(n, mk(3, nil))
end
def alt(n, k)
  x = n
  y = mk(k, nil)
  while k > 0
    t = x
    x = y
    y = t
    mk(k, nil)
    k -= 1
  end
  first(x, y)
end
def ornil(n, k) = n || mk(k, nil)
def andnil(n, k) = n && mk(k, nil)
def maybe(k)
  if k > 2
    mk(k, nil)
  end
end
def early(n, k)
  return n if k == 0
  m = mk(k, n)
  while k > 0
    return m if k == 2
    m = mk(k, m)
    k -= 1
  end
  nil
end
def str(n)
  s = "neg"
  s = "pos" if n > 0
  s
end
def pickstr(s, n)
  t = s
  while n > 0
    mk(n, nil)
    n -= 1
  end
  t
end
def rec(n, d)
  return n if d == 0
  a = rec(mk(d, n), d - 1)
  b = rec(n, d - 1)
  first(a, b)
end
def unused(n)
  mk(n, nil)
  x = mk(n, nil)
  n
end
# (each allocates before the branch its frame is set up in, and in it)
def late(n)
  mk(n, nil)
  return nil if n < 0
  a = mk(n + 1, nil)
  mk(n + 2, nil)
  n > 1 ? a : nil
end
def late_join(b, n)
  mk(n, nil)
  return nil if n == 0
  a = (n > 1 ? b : nil) || mk(n, nil)
  mk(n + 1, nil)
  return a if n > 0
  nil
end
def late_unset(n)
  mk(n, nil)
  if n > 0
    a = mk(n, nil) if a.nil?
    mk(n + 1, nil)
    return a
  end
  nil
end
def sum(l)
  s = 0
  while l
    s = s * 31 % 1000003 + l.v
    l = l.nxt
  end
  s
end
i = 0
r = 0
while i < 3000
  b = mk(i, nil)
  r += sum(keep(b, i % 6)) + sum(held(b)) + sum(alt(b, i % 5)) + sum(ornil(nil, i)) + sum(ornil(b, i))
  r += sum(andnil(b, i)) + sum(andnil(nil, i)) + sum(maybe(i % 5)) + sum(early(b, i % 4)) + unused(i)
  r += sum(nil_and_new(b)) + sum(nil_and_new(nil)) + pickstr("ab" + i.to_s, i % 7).size + str(i % 2).size
  r += sum(rec(b, 4))
  r += sum(late(i % 4 - 1)) + sum(late_join(b, i % 3)) + sum(late_unset(i % 3))
  i += 1
end
p r

# Order and GC roots across two allocating arguments (without arrays).
def pick2(a, b, flag) = flag ? a : b
def order_pair(n) = pick2(mk(n, nil), mk(n + 1, nil), n > 2)
p order_pair(1).v, order_pair(5).v
