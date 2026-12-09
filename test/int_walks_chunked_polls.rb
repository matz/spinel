# spinel: int64 -- walks at the ends of a 64-bit Integer; not run on a 32-bit target
# spinel: gc-stress
# An Integer walk by a block -- an inclusive Range's `each` (`(lo..hi).each
# { |k| }`, held in a local too), one whose block takes no parameter,
# `lo.upto(hi)`, `hi.downto(lo)` and a Range's `step(n)` -- counts its
# passes, and in a block loop's region polls once per run of up to 1024 of
# them, ahead of its test, as `n.times` does; one whose passes left fit in
# one run runs them as a plain loop. Each shape below runs across the edges
# of a run (no pass, one, 1023, 1024, 1025, 2049), from 0 and from a start
# past it, in a threaded program, while another thread allocates, so
# collections stop the loops at their polls.

def isum(a, lo, hi)
  s = 0
  (lo..hi).each { |k| s += a[k] }
  s
end

# the Range held in a local, its ends not literals
def lsum(a, lo, hi)
  s = 0
  r = (lo..hi)
  r.each { |k| s += a[k] }
  s
end

# a block that takes no value: the walk only counts
def pcount(w, lo, hi)
  s = 0
  (lo..hi).each { s += w[s % 7] }
  (lo...hi).each { s -= w[s % 5] }
  s
end

def usum(a, lo, hi)
  s = 0
  lo.upto(hi) { |k| s += a[k] }
  s
end

def dsum(a, lo, hi)
  s = 0
  hi.downto(lo) { |k| s = s * 3 % 1000003 + a[k] }
  s
end

def ssum(a, lo, hi)
  s = 0
  (lo...hi).step(3) { |k| s += a[k] }
  (lo..hi).step(2) { |k| s += a[k] * 5 }
  s
end

# a `next` ends a pass early
def ievens(a, lo, hi)
  s = 0
  (lo..hi).each do |k|
    next if a[k].odd?
    s += a[k]
  end
  s
end

# a store into the array the walk reads, which cannot move the walk's end
def ufill(r, lo, hi)
  lo.upto(hi) { |k| r[k] = k * 2 }
  r.sum
end

# the block's parameter written: the walk goes on from its own count
def ibump(lo, hi)
  s = 0
  (lo..hi).each do |k|
    k += 1
    s += k
  end
  s
end

# a raise midway through a run (the second, at the 1501st pass)
def iuntil_zero(lo, hi)
  s = 0
  (lo..hi).each { |k| s += 3000 / (k - 1500) }
  s
rescue ZeroDivisionError => e
  [s, e.message]
end

def ints(n) = Array.new(n) { |k| k % 7 + 1 }

def row(n, lo)
  a = ints(lo + n)
  hi = lo + n - 1
  [n, lo, isum(a, lo, hi), lsum(a, lo, hi), pcount(ints(7), lo, hi), usum(a, lo, hi), dsum(a, lo, hi), ssum(a, lo, hi),
   ievens(a, lo, hi), ufill(Array.new(lo + n, 0), lo, hi), ibump(lo - n, lo)]
end

$stop = false
ready = Queue.new
churn = Thread.new do
  junk = 0
  loop do
    x = Array.new(64) { |k| "s#{k}" }
    junk += x.size
    ready << true if junk == x.size
    break if $stop
    Thread.pass
  end
  junk > 0
end
# (the loops start once the allocating thread has, so it runs beside them)
ready.pop

work = Thread.new do
  out = []
  [0, 1, 1023, 1024, 1025, 2049].each { |n| [0, 7].each { |lo| out << row(n, lo) } }
  out << iuntil_zero(0, 3000)
  # the ends of the word: a walk that counts its passes never steps past its
  # last value
  big = 9223372036854775807
  t = []
  ((big - 3)..big).each { |k| t << big - k }
  (big - 2).upto(big) { |k| t << big - k }
  ((big - 10)..big).step(4) { |k| t << big - k }
  ((big - 10)...big).step(5) { |k| t << big - k }
  out << t
  t = []
  ((-big - 1)..(-big + 2)).each { |k| t << k + big }
  (-big + 1).downto(-big - 1) { |k| t << k + big }
  ((-big + 8)..(-big - 1)).step(-3) { |k| t << k + big }
  out << t
  # no pass, and one
  t = []
  (5..4).each { |k| t << k }
  5.upto(4) { |k| t << k }
  4.downto(5) { |k| t << k }
  (5...5).step(2) { |k| t << k }
  (1..5).step(-1) { |k| t << k }
  (5..5).each { |k| t << k }
  5.downto(5) { |k| t << k }
  (5..1).step(-2) { |k| t << k }
  out << t
  out
end

work.value.each { |r| p r }
$stop = true
p churn.value
