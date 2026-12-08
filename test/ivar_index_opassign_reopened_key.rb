# spinel: gc-stress
# Statement-form `@hz[<call>] += r` where the call reaches program code that
# reassigns @hz and then allocates: each must keep the receiver root, or the
# old Array is collected before the write reads it.
$hs = []

class Integer
  def abs
    $hs.each { |h| h.swap }
    $junk = Array.new(64) { |i| "j#{i}" * 8 }
    self < 0 ? -self : self
  end
end

class String
  def getbyte(i)
    $hs.each { |h| h.swap }
    $junk = Array.new(64) { |i| "j#{i}" * 8 }
    bytes[i]
  end
end

module Pre
  def zero?
    $hs.each { |h| h.swap }
    $junk = Array.new(64) { |i| "j#{i}" * 8 }
    super
  end
end
class Float
  prepend Pre
end

module Math
  def self.sqrt(x)
    $hs.each { |h| h.swap }
    $junk = Array.new(64) { |i| "j#{i}" * 8 }
    x ** 0.5
  end
end

class H
  attr_reader :hz
  def initialize = (@hz = Array.new(8, 0.0))
  def swap = (@hz = Array.new(8) { |i| i * 100.0 })
  def s_abs(k, r)
    @hz[(k - 9).abs % 8] += r
    0
  end
  def s_getbyte(s, r)
    @hz[s.getbyte(0) % 8] += r
    0
  end
  def s_zero(f, r)
    @hz[f.zero? ? 1 : 2] += r
    0
  end
  def s_sqrt(x, r)
    @hz[Math.sqrt(x).to_i % 8] += r
    0
  end
end

def via_reader(h, k, r)
  h.hz[(k - 9).abs % 8] += r
  0
end

h = H.new
$hs << h
h.s_abs(3, 1.5); p h.hz
h.s_getbyte("ab", 2.5); p h.hz
h.s_zero(0.0, 3.5); p h.hz
h.s_sqrt(16, 4.5); p h.hz
via_reader(h, 2, 5.5); p h.hz
