# frozen_string_literal: true
require "delegate"

old = $stdout

class BufOut
  attr_reader :buf
  def initialize = @buf = []
  def write(*a) = (@buf.concat(a); a.sum(&:bytesize))
end

# 1. Recursive to_ary returning a fresh Array containing self or a cycle
class Fresh
  def to_ary = [self]
end
class Pair
  attr_accessor :other
  def to_ary = [@other]
end
class FreshOnce
  def to_ary = [42]
end
class FreshBomb
  def initialize = @n = 0
  def to_ary
    @n += 1
    raise "to_ary called twice" if @n > 1
    [self]
  end
end
class OnceCycle
  def initialize = @n = 0
  def to_ary
    @n += 1
    @n == 1 ? [self] : nil
  end
end
class RefArr
  attr_accessor :a
  def to_ary = @a
end

puts Fresh.new
pa, pb = Pair.new, Pair.new
pa.other = pb
pb.other = pa
puts pa

out_fresh = BufOut.new
$stdout = out_fresh
puts Fresh.new
puts pa
f1 = FreshOnce.new
puts [f1, f1]
puts FreshBomb.new
puts OnceCycle.new
ro = RefArr.new
ra = [ro]
ro.a = ra
puts ra
$stdout = old
p fresh_custom: out_fresh.buf

# 2. SimpleDelegator wrapping a target with puts and putc, or write alone
class TargetFull
  attr_reader :log
  def initialize = @log = []
  def write(*a) = (@log << [:write, a]; 0)
  def puts(*a) = (@log << [:puts, a]; :puts_ret)
  def putc(c) = (@log << [:putc, c]; :putc_ret)
end
class TargetPriv
  attr_reader :log
  def initialize = @log = []
  def write(*a) = (@log << [:write, a]; 0)
  private def puts(*a) = (@log << [:puts, a]; :priv_puts)
  private def putc(c) = (@log << [:putc, c]; :priv_putc)
end

tf = TargetFull.new
$stdout = SimpleDelegator.new(tf)
r_full = [puts("hi"), putc(65), print("pr")]
$stdout = old
p sd_full: [r_full, tf.log]

tb = BufOut.new
$stdout = SimpleDelegator.new(tb)
r_buf = [puts("hi2"), putc(66)]
$stdout = old
p sd_buf: [r_buf, tb.buf]

tp = TargetPriv.new
$stdout = SimpleDelegator.new(tp)
r_priv = [puts("hi3"), putc(67)]
$stdout = old
p sd_priv: [r_priv, tp.log]

tf_nested = TargetFull.new
$stdout = SimpleDelegator.new(SimpleDelegator.new(tf_nested))
r_nested = [puts("nested"), putc(68), print("np")]
$stdout = old
p sd_nested: [r_nested, tf_nested.log]

class MyBasicTarget < BasicObject
  def respond_to?(m, priv = false) = m == :hi
  def hi = :from_basic
end
p sd_basic: [SimpleDelegator.new(MyBasicTarget.new).hi, SimpleDelegator.new(SimpleDelegator.new(MyBasicTarget.new)).hi]

# 3. putc on custom $stdout ignores Integer#chr redefinition and writes ASCII-8BIT low byte
out_chr = BufOut.new
$stdout = out_chr
class Integer
  alias orig_chr_writerfix chr
  def chr(*) = raise("Integer#chr called")
end
begin
  r_chr = [putc(65), putc(65 + 256), putc(-1)]
ensure
  class Integer
    alias chr orig_chr_writerfix
    remove_method :orig_chr_writerfix
  end
  $stdout = old
end
p putc_chr: [r_chr, out_chr.buf.map(&:bytes), out_chr.buf.map { |s| s.encoding.name }]

# 4. p re-reads $stdout after inspect and for each argument
class SwitchInspect
  def initialize(target, label) = (@target = target; @label = label)
  def inspect
    $stdout = @target
    @label
  end
end
out_a = BufOut.new
out_b = BufOut.new
out_c = BufOut.new
$stdout = out_a
p SwitchInspect.new(out_b, "FIRST"), SwitchInspect.new(out_c, "SECOND")
$stdout = old
p switch_inspect: [out_a.buf, out_b.buf, out_c.buf]

# Reassigning $stdout from default STDOUT inside inspect
out_d = BufOut.new
p SwitchInspect.new(out_d, "FROM_DEFAULT"), SwitchInspect.new(old, "BACK_TO_DEFAULT")
$stdout = old
p switch_from_default: out_d.buf

# Reassigning $stdout inside write during multi-arg p (vararg and single-arg write)
class SwitchWrite
  attr_reader :buf
  def initialize(nxt) = (@nxt = nxt; @buf = [])
  def write(*a)
    @buf.concat(a)
    $stdout = @nxt
    a.sum(&:bytesize)
  end
end
class SwitchOneWrite
  attr_reader :buf
  def initialize(nxt) = (@nxt = nxt; @buf = [])
  def write(s)
    @buf << s
    $stdout = @nxt
    s.bytesize
  end
end

out_w2 = BufOut.new
sw1 = SwitchWrite.new(out_w2)
$stdout = sw1
p "one", "two"
$stdout = old
p switch_write: [sw1.buf, out_w2.buf]

out_ow2 = BufOut.new
sw2 = SwitchOneWrite.new(out_ow2)
$stdout = sw2
p "three", "four"
$stdout = old
p switch_one_write: [sw2.buf, out_ow2.buf]
