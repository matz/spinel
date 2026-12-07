# spinel: gc-stress
# An element op-assign on an ivar's Array (or a reader's) whose index holds a
# builtin read -- IO::Buffer#get_value, String#getbyte and #bytesize, an
# Integer's or Float's abs / to_i, Math.sqrt -- runs no code of the program's
# that could drop the Array, so its holder keeps it: the receiver needs no GC
# root per pass, as with the index hoisted into a local first.
W = 8

class Hist
  attr_reader :hz, :cnt

  def initialize
    @hz = Array.new(4 * W, 0.0)
    @cnt = Array.new(4 * W, 0)
  end

  def by_buffer(rows, resid, n, nf)
    j = 0
    while j < n
      r = resid[j]
      ro = j * nf
      k = 0
      while k < nf
        @hz[k * W + rows.get_value(:U8, ro + k)] += r
        @cnt[k * W + rows.get_value(:U8, ro + k)] += 1
        k += 1
      end
      j += 1
    end
    0
  end

  def by_string(s, w)
    i = 0
    while i < s.bytesize
      @hz[s.getbyte(i) % W] += w
      @cnt[(s.bytesize - i) % W] += 1
      i += 1
    end
    0
  end

  def by_number(n, w)
    i = 0
    while i < n
      @hz[(i - 5).abs % W] += w
      @cnt[(i * 1.5).to_i % W] += 1
      @hz[Math.sqrt(i).to_i % W] += 0.5
      i += 1
    end
    0
  end

  # (the value form keeps its root: the receiver's temp is read back inside
  # the sum, beside a call that replaces @hz and allocates)
  def churn
    @hz = @hz.dup
    Array.new(64) { |i| "c#{i}" * 4 }.size
  end

  def by_value(k, r) = (@hz[(k - 9).abs % W] += r) + churn
end

# (a reader's answer is held by its object as an ivar is: with a key that
# only reads, the receiver needs no root either)
def by_reader(h, n)
  i = 0
  while i < n
    h.hz[(i * 3) % W] += 0.25
    i += 1
  end
  0
end

nf = 4
n = 6
rows = IO::Buffer.new(n * nf)
i = 0
while i < n * nf
  rows.set_value(:U8, i, (i * 5 + 1) % W)
  i += 1
end
resid = Array.new(n) { |x| x * 0.5 - 1.0 }

h = Hist.new
h.by_buffer(rows, resid, n, nf)
p h.hz.sum, h.cnt.sum
h.by_string("hello, world", 2.0)
p h.hz.sum, h.cnt.sum
h.by_number(12, 1.0)
p h.hz.sum, h.cnt.sum
by_reader(h, 7)
p h.hz.sum, h.cnt.sum
p h.hz[0, 8], h.cnt[0, 8]
p h.by_value(3, 0.5), h.by_value(14, 1.0)
p h.hz[0, 8]
