# A push in a loop whose arrays the header cache holds: every array it may
# grow is read again after it, where the push is the value of a `(s; push)`
# sequence, directly or as the last of an `if` / `unless` that is that value,
# or an operand of `&&` (emitted as an expression, so not cached); where its
# receiver is computed and may pick another array after the push; and where
# its argument
# assigns the receiver's variable (the push goes onto the old array). Each
# loop stores into the array after the push: a store through a header the
# push left stale went into the old buffer and was lost.

def paren_tail(a, b, n)
  s = 0
  i = 0
  while i < n
    s += b[i]
    (i; a << i)
    a[0] = a[0] + 1
    s += a[0] + a[a.length - 1]
    i += 1
  end
  s
end

def nested_paren_tail_if(a, b, n)
  s = 0
  i = 0
  while i < n
    s += b[i]
    (i; (j = i; a << j)) if i >= 0
    a[0] = a[0] + 1
    s += a[0] + a[a.length - 1]
    i += 1
  end
  s
end

def and_paren_tail(a, b, n)
  s = 0.0
  i = 0
  while i < n
    s += b[i]
    i >= 0 && (i; a << i * 0.5)
    a[0] = a[0] + 1.0
    s += a[0] + a[a.length - 1]
    i += 1
  end
  s
end

def if_tail_of_paren(a, b, n)
  s = 0
  i = 0
  while i < n
    s += b[i]
    (i; if i < 0 then 0 elsif i < 0 then 1 else a << i end)
    a[0] = a[0] + 1
    s += a[0] + a[a.length - 1]
    i += 1
  end
  s
end

def unless_tail_of_paren(a, b, n)
  s = 0
  i = 0
  while i < n
    s += b[i]
    (i; a << i unless i < 0)
    a[0] = a[0] + 1
    s += a[0] + a[a.length - 1]
    i += 1
  end
  s
end

def and_operand_push(a, b, n)
  s = 0
  i = 0
  while i < n
    s += b[i]
    i >= 0 && (a << i)
    a[0] = a[0] + 1
    s += a[0] + a[a.length - 1]
    i += 1
  end
  s
end

def picked_receiver(a, d, t, n)
  s = 0
  i = 0
  while i < n
    s += a[0] + a[a.length - 1] + d[0]
    (a.length < t ? a : d) << i
    a[0] = a[0] + 1
    d[0] = d[0] + 1
    i += 1
  end
  s
end

def block_paren_tail(a, b)
  s = 0
  b.each do |x|
    s += x + a[0] + a[a.length - 1]
    (x; a << x)
    a[0] = a[0] + 1
  end
  s
end

def rebound_local(a, b, n)
  c = a
  s = 0
  i = 0
  while i < n
    s += c[0] + c[c.length - 1]
    a << (a = b; i)
    a = c
    c[0] = c[0] + 1
    i += 1
  end
  s
end

class Holder
  def initialize = (@a = [7]; @b = [1, 2])
  def rebound(n)
    c = @a
    s = 0
    i = 0
    while i < n
      s += c[0] + c[c.length - 1]
      @a << (@a = @b; i)
      @a = c
      c[0] = c[0] + 1
      i += 1
    end
    s
  end
  def len = @a.length
  def first = @a[0]
end

n = ARGV.length + 3000
b = Array.new(n) { |k| k % 3 }
fb = Array.new(n) { |k| k * 0.25 }
a = [7]
p paren_tail(a, b, n), a.length, a[0]
a = [7]
p nested_paren_tail_if(a, b, n), a.length, a[0]
fa = [7.0]
p and_paren_tail(fa, fb, n), fa.length, fa[0]
a = [7]
p if_tail_of_paren(a, b, n), a.length, a[0]
a = [7]
p unless_tail_of_paren(a, b, n), a.length, a[0]
a = [7]
p and_operand_push(a, b, n), a.length, a[0]
r = (1..40).map do |t|
  a = [7]
  d = [5]
  [picked_receiver(a, d, t, ARGV.length + 50), a.length, a[0], d.length, d[0]]
end
p r.map { |x| x[0] }.sum, r.count { |x| x[2] == 57 && x[4] == 55 }
a = [7]
p block_paren_tail(a, b), a.length, a[0]
a = [7]
bb = [1, 2]
p rebound_local(a, bb, n), a.length, bb.length, a[0]
h = Holder.new
p h.rebound(n), h.len, h.first
