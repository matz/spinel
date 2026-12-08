# A push onto an Integer or Float Array in a loop keeps the loop's cached
# array headers: after it the loop reads again the header of the array it
# pushed onto, which may have grown and moved, and the loop's proofs count
# the push as a store. A push whose value is read, or of two values, leaves
# the loop as it was.

# reads two arrays, pushes onto three others
def score(counts, sums, n, min, cf, ct, cm)
  oc = 0
  oz = 0.0
  t = 0
  while t < n
    oc += counts[t]
    oz += sums[t]
    if oc >= min
      cf << t
      ct << oc
      cm << oz * oz / oc
    end
    t += 1
  end
end
counts = Array.new(64) { |i| (i * 7919) % 13 }
sums = Array.new(64) { |i| ((i * 104729) % 1000) / 100.0 - 5.0 }
cf = [0]; ct = [0]; cm = [0.0]
cf.clear; ct.clear; cm.clear
score(counts, sums, 64, 5, cf, ct, cm)
p cf.length, cf.sum, ct.sum, cm.sum.round(6)

# a queue that grows while it is walked
def bfs(q)
  i = 0
  while i < q.size
    v = q[i]
    q << v * 2 + 1 if v < 500
    i += 1
  end
  q
end
q = bfs([1, 2])
p q.size, q.sum, q[-1]

# each over the array its block pushes onto sees the growth
def grow_each(a)
  a.each { |x| a << x + 3 if x < 12 }
  a
end
p grow_each([1, 2, 3])

# a.size.times counts the length at the call
def times_len(a, reps)
  r = 0
  while r < reps
    a.size.times { |i| a << a[i] + 1 if a[i] < 40 }
    r += 1
  end
  a
end
b = times_len([1, 2], 3)
p b.size, b.sum

# pushed through one name, read through another
def alias_push(a, n)
  b = a
  s = 0
  i = 0
  while i < n
    b << i
    s += a[a.size - 1] + a.size + a[0]
    i += 1
  end
  s
end
p alias_push([7], 40)

# a Float array, read back after each push
def float_push(f, n)
  i = 0
  t = 0.0
  while i < n
    f.push(i * 0.5)
    t += f[f.size - 1] + f[0]
    i += 1
  end
  t
end
p float_push([0.25], 40)

# a frozen array raises out of the loop
def frozen_push(a, src)
  i = 0
  s = 0
  while i < src.size
    s += src[i]
    a << s
    i += 1
  end
  s
end
fa = [1].freeze
begin
  frozen_push(fa, [1, 2, 3])
rescue => e
  p e.class
end
p fa

# a nil in the array
def nil_push(a, n)
  i = 0
  s = 0
  while i < n
    a << i
    v = a[i]
    s += v.nil? ? 100 : v
    i += 1
  end
  s
end
p nil_push([nil, 3], 6)

# each_with_index's block pushes onto an array it reads
def ewi_push(src, out)
  src.each_with_index { |x, j| out << x + j; out << out[out.size - 2] }
  out
end
p ewi_push([5, 6, 7], [0])

# the inner loop pushes, the outer one reads
def nest_push(n)
  acc = [0]
  k = 0
  while k < n
    j = 0
    while j < 3
      acc << acc[acc.size - 1] + j + k
      j += 1
    end
    k += 1
  end
  acc
end
p nest_push(4)

# Integer#<< is a shift, not a push
def shift_loop(a)
  i = 0
  s = 0
  while i < a.size
    s ^= (a[i] << 3)
    i += 1
  end
  s
end
p shift_loop([1, 2, 3, 400])

# a push whose value is read
def value_if(a, src)
  i = 0
  s = 0
  while i < src.size
    v = (a << src[i] if src[i] > 0)
    s += a[0] + a[a.size - 1] + (v ? v.size : 0)
    i += 1
  end
  s
end
p value_if([9], (1..40).map { |x| x % 7 == 0 ? -x : x })

def value_ternary(a, src)
  i = 0
  s = 0
  while i < src.size
    w = src[i].odd? ? (a << src[i]) : a
    s += a[0] + w.size
    i += 1
  end
  s
end
p value_ternary([3], (1..40).to_a)

def value_seq(a, src)
  i = 0
  s = 0
  while i < src.size
    z = (a << src[i]; a[0] + src[i])
    s += z + a[a.size - 1]
    i += 1
  end
  s
end
p value_seq([4], (1..40).to_a)

# blocks that push as their last statement
def block_push(a, src)
  s = 0
  src.each { |x| s += a[0]; a << x }
  [s, a.size, a.sum]
end
p block_push([6], (1..40).to_a)

def times_push(a, n)
  s = 0
  n.times { |i| s += a[0] + a[i]; a << i }
  [s, a.size]
end
p times_push([2], 40)

# two values in one push
def two_values(a, src)
  i = 0
  s = 0
  while i < src.size
    a.push(src[i], a[0]) unless src[i] % 3 == 0
    s += a[0] + a[a.size - 2]
    i += 1
  end
  s
end
p two_values([5], (1..40).to_a)

# an instance variable's array and a reader's
class Box
  attr_reader :items
  def initialize; @items = [0.5]; @w = [1.0]; end
  def fill(src)
    i = 0
    t = 0.0
    while i < src.size
      @items << src[i] * 2.0
      @w << @items[0]
      t += @w[@w.size - 1] + @items[i]
      i += 1
    end
    t
  end
end
p Box.new.fill((1..40).map { |x| x + 0.5 })

def reader_push(bx, src)
  i = 0
  s = 0.0
  while i < src.size
    bx.items << src[i]
    s += bx.items[0] + bx.items[bx.items.size - 1]
    i += 1
  end
  s
end
p reader_push(Box.new, (1..40).map { |x| x * 0.25 })

# a parenthesized push is its parentheses' value, at statement position
def paren_split(n, evens, odds)
  i = 0
  while i < n
    i.even? ? (evens << i) : (odds << i)
    evens[0] += 1
    i += 1
  end
  [evens[0], evens.size, odds.size]
end
p paren_split(100, [0], [0])

def paren_forms(a, f, n)
  i = 0
  while i < n
    (a << i)
    (a << i) if i.odd?
    unless i % 3 == 0 then ((a << i)) end
    (f << i * 0.5)
    a[0] += 1
    f[0] += 1.0
    i += 1
  end
  [a[0], a.size, f[0], f.size]
end
p paren_forms([0], [0.0], 100)

def paren_blocks(a, src)
  src.size.times { |j| (a << j); a[0] += 1 }
  src.each { |j| a[0] += 1; (a << j) }
  [a[0], a.size]
end
p paren_blocks([0], (1..100).to_a)
