class Node
  attr_accessor :v, :nxt
  def initialize(v, nxt)
    @v = v
    @nxt = nxt
  end
end
def mk(v, n) = Node.new(v, n)
def pick(a, b) = a
def second(a, b) = b
def nil_and_new(n) = pick(n.nil?, mk(1, nil))
def keep(n, k)
  a = mk(k, n)
  b = mk(k + 1, a)
  c = pick(a, mk(k + 2, b))
  k > 3 ? b : c
end
def clamp(x, lo, hi)
  return lo if x < lo
  return hi unless x <= hi
  x
end
def collatz(n)
  steps = 0
  while n != 1
    if n % 2 == 0
      n = n / 2
    else
      n = 3 * n + 1
    end
    steps += 1
  end
  steps
end
def brk(n)
  i = 0
  t = 0
  while true
    i += 1
    next if i % 3 == 0
    break if i > n
    j = 0
    until j >= i
      j += 1
      next if j == 2
      break if j > 5
      t += clamp(j, 2, 4)
    end
  end
  t
end
def forever(n)
  while true
    n -= 1
    return n if n < 0
  end
end
def logic(a, b, c) = (a && !b) || (c && (a || b))
def orval(s, t) = s || t
def andval(s, t) = s && t
def name(n) = n > 0 ? "pos" : (n == 0 ? "zero" : "neg")
def fl(x, n)
  y = 0.0
  while n > 0
    y += x * n - y / 2
    n -= 1
  end
  -y
end
def div(a, b) = a / b
def mod(a, b) = a % b
def opdiv(a, b)
  a /= b
  a
end
def swap(a, b, n)
  while n > 0
    t = a
    a = b
    b = t - a
    n -= 1
  end
  a * 1000 + b
end
def big(n)
  r = 1
  while n > 0
    r = r * n
    n -= 1
  end
  r
end
def side(n)
  puts_it(n) if n > 1
  nil
end
def puts_it(n) = n
def order(x)
  x + (x = x * 2) + x
end
def chain(n)
  l = nil
  i = 0
  while i < n
    l = mk(i, l)
    i += 1
  end
  l
end
def ov(a, b) = a + b
def neg(a) = -a
def eqb(a, b) = a == b
p nil_and_new(nil), nil_and_new(mk(1, nil))
p keep(nil, 1).v, keep(nil, 9).v, keep(mk(5, nil), 2).nxt.v
p clamp(1, 2, 5), clamp(9, 2, 5), clamp(3, 2, 5)
p collatz(27), brk(12), forever(3)
[true, false].each { |a| [true, false].each { |b| [true, false].each { |c| p logic(a, b, c) } } }
p orval(nil, "t"), orval("s", "t"), andval(nil, "t"), andval("s", "t"), andval("s", nil)
p name(1), name(0), name(-1)
p fl(1.5, 10), div(7, 2), div(-7, 2), mod(-7, 3), opdiv(9, -2), swap(1, 2, 7)
begin; div(1, 0); rescue ZeroDivisionError => e; p e.message, e.backtrace&.first; end
begin; mod(1, 0); rescue ZeroDivisionError => e; p e.message; end
begin; opdiv(1, 0); rescue ZeroDivisionError => e; p e.message; end
p big(20), side(1), side(2), order(3)
n = 0
l = chain(200_000)
while l
  n += l.v
  l = l.nxt
end
p n, ov(1, 2), neg(5), eqb(true, false), eqb(true, true)

# Call site recording an uplevel frame for warn(..., uplevel: 1) must be refused.
def emit_warn(x)
  warn "lir-uplevel-check", uplevel: 1
  x
end
def warn_caller(x)
  emit_warn(x)
end
p warn_caller(7)
