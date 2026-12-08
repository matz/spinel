# spinel: int64 -- walks at the ends of a 64-bit Integer; not run on a 32-bit target
# spinel: gc-stress
# An exclusive Integer Range's `each` (`(lo...hi).each { |k| }`) walks a
# counter from lo up to hi, and in a block loop's region polls once per run
# of up to 1024 passes, ahead of its test, as `n.times` does; one whose
# passes left fit in one run runs them as a plain loop. Each shape below
# runs across the edges of a run (no pass, one, 1023, 1024, 1025, 2049),
# from 0 and from a start past it, in a threaded program, while another
# thread allocates, so collections stop the loops at their polls.

def rsum(a, lo, hi)
  s = 0
  (lo...hi).each { |k| s += a[k] }
  s
end

# a `next` ends a pass early
def revens(a, lo, hi)
  s = 0
  (lo...hi).each do |k|
    next if a[k].odd?
    s += a[k]
  end
  s
end

# a store into the array the walk reads, which cannot move the Range's end
def rfill(r, lo, hi)
  (lo...hi).each { |k| r[k] = k * 2 }
  r.size
end

# the block's parameter written: the walk goes on from its own counter
def rbump(lo, hi)
  s = 0
  (lo...hi).each do |k|
    k += 1
    s += k
  end
  s
end

# a raise midway through a run (the second, at the 1501st pass)
def runtil_zero(lo, hi)
  s = 0
  (lo...hi).each { |k| s += 3000 / (k - 1500) }
  s
rescue ZeroDivisionError => e
  [s, e.message]
end

def ints(n) = Array.new(n) { |k| k % 7 + 1 }

def row(n, lo)
  a = ints(lo + n)
  [n, lo, rsum(a, lo, lo + n), revens(a, lo, lo + n), rfill(Array.new(lo + n, 0), lo, lo + n), rbump(lo - n, lo)]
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
  out << runtil_zero(0, 3000)
  # the ends of the word: a counter that stops short of its end never passes it
  big = 9223372036854775807
  t = []
  ((big - 3)...big).each { |k| t << big - k }
  out << t
  t = []
  ((-big - 1)...(-big + 2)).each { |k| t << k + big }
  out << t
  out
end

work.value.each { |r| p r }
$stop = true
p churn.value
