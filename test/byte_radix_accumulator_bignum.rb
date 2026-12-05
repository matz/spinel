# spinel: int64
# A loop that builds a number a byte at a time grows past 64 bits as Ruby's
# Integer does, while a decimal digit loop, and a fixed-width field reader
# whose literal bound keeps it inside 62 bits, stay machine integers
def mul_add(s)
  n = 0
  i = 0
  while i < s.bytesize
    n = n * 256 + s.getbyte(i)
    i += 1
  end
  n
end

def shift_or(s)
  n = 0
  i = 0
  while i < s.bytesize
    n = (n << 8) | s.getbyte(i)
    i += 1
  end
  n
end

def shift_xor(s)
  n = 0
  i = 0
  while i < s.bytesize
    n = (n << 8) ^ s.getbyte(i)
    i += 1
  end
  n
end

def lit_first(s)
  n = 0
  i = 0
  while i < s.bytesize
    n = s.getbyte(i) + 65536 * n
    i += 2
  end
  n
end

def words(s)
  n = 0
  i = 0
  while i < s.bytesize
    n = (n << 16) | s.byteslice(i, 2).unpack1("n")
    i += 2
  end
  n
end

def digits(s)
  n = 0
  i = 0
  while i < s.bytesize
    n = n * 10 + (s.getbyte(i) - 48)
    i += 1
  end
  n
end

def u32(s, off)
  n = 0
  i = 0
  while i < 4
    n = n * 256 + s.getbyte(off + i)
    i += 1
  end
  n
end

def u16(s, off)
  n = 0
  i = 0
  while i < 2
    n = (n << 8) | s.getbyte(off + i)
    i += 1
  end
  n
end

def u64(s)
  n = 0
  i = 0
  while i <= 7
    n = (n << 8) | s.getbyte(i)
    i += 1
  end
  n
end

nine = "\x01" * 9
p mul_add(nine)
p shift_or(nine)
p shift_xor(nine)
p mul_add("\x01\x02")
p shift_or("")
p lit_first("\x01\x02" * 6)
p words("\xff\xfe" * 6)
p mul_add("\xff" * 32) == 2**256 - 1
p shift_or("\x00" * 12 + "\x05") == 5
p digits("123456789012345678")
p digits("42") + 1

hdr = "\x00\x00\x01\x10\x00\x05payload".b
len = u32(hdr, 0)
p len, len.class, len + 1, len % 7
p (0...len % 5).to_a, len.times.first(2)
case len when 272 then p :hit else p :miss end
w = u16(hdr, 4)
p w, w * 3, (0...w).to_a
case w when 5 then p :hit else p :miss end
p u64("\xff" * 8), u64("\x00" * 7 + "\x09")

# Each case below runs in a method of its own, so its locals are its own:
# a shift of 64, a step from another local on the left, two steps added
# together, a counter that a pass may skip, starts below 0 or is a
# parameter, a `retry` that repeats the step, and two steps a pass or a
# step in an inner loop each grow past 64 bits
def shift64
  n = 0; k = 0
  while k < 3; n = (n << 64) | 1; k += 1; end
  n
end
def other_left
  m = 1; n = 0; i = 0
  while i < 9; n = (m << 8) + (n << 8); i += 1; end
  n
end
def carry
  n = 0; m = 1; i = 0
  while i < 2
    n = (m << 31) + (n << 31)
    m = n
    i += 1
  end
  n
end
def skip_step
  i = 0; j = 0; n = 0
  while i < 4; n = n * 256 + 1; j += 1; break if j == 12; end
  n
end
def below_zero
  i = -8; n = 0
  while i < 4; n = n * 256 + 1; i += 1; end
  n
end
def from(i)
  n = 0
  while i < 4; n = n * 256 + 1; i += 1; end
  n
end
def retried
  i = 0; j = 0; n = 0
  while i < 4
    begin
      n = n * 256 + 1
      j += 1
      raise "again" if j < 12
    rescue
      retry
    end
    i += 1
  end
  n
end
def two_steps
  i = 0; n = 0
  while i < 6; n = n * 256 + 1; n = n * 256 + 1; i += 1; end
  n
end
def inner_loop
  i = 0; n = 0
  while i < 6
    q = 0
    while q < 3; n = n * 256 + 1; q += 1; end
    i += 1
  end
  n
end
p shift64, other_left, carry, skip_step, below_zero, from(-8)
p retried, two_steps, inner_loop

# the bound counts the width of what is added to the step: a literal wider
# than the step, or an operand of unknown width (a local, a parameter or a
# call holding a Bignum), carries past 64 bits within the same four passes,
# and a byte read, a mask or a local set from one stays an Integer; so does
# a value the accumulator enters the loop with
def wide_add
  n = 0; i = 0
  while i < 4; n = n * 256 + 1125899906842624; i += 1; end
  n
end
def wide_pow
  n = 0; i = 0
  while i < 4; n = (n << 8) | 2**50; i += 1; end
  n
end
def narrow_add
  n = 0; i = 0
  while i < 4; n = n * 256 + 255; i += 1; end
  n
end
def wide_local
  b = 2**50; n = 0; i = 0
  while i < 4; n = n * 256 + b; i += 1; end
  n
end
def wide_param(b)
  n = 0; i = 0
  while i < 4; n = n * 256 + b; i += 1; end
  n
end
def wide_call
  n = 0; i = 0
  while i < 4; n = (n << 8) | fifty; i += 1; end
  n
end
def fifty = 2**50
def byte_local(s)
  n = 0; i = 0
  while i < 4; b = s.getbyte(i); n = n * 256 + b; i += 1; end
  n
end
def bytes_at(s)
  n = 0; i = 0
  while i < 4; n = n * 256 + s.bytes[i]; i += 1; end
  n
end
def masked(x)
  n = 0; i = 0
  while i < 4; n = (n << 8) | (x & 0xff); i += 1; end
  n
end
p wide_add, wide_pow, narrow_add, narrow_add == 2**32 - 1
def seeded
  n = 2**40; i = 0
  while i < 4; n = n * 256 + 1; i += 1; end
  n
end
def seeded_param(n)
  i = 0
  while i < 4; n = (n << 8) | 1; i += 1; end
  n
end
def seeded_small
  n = 255; i = 0
  while i < 4; n = n * 256 + 255; i += 1; end
  n
end
p wide_local, wide_param(2**50), wide_call
p seeded, seeded_param(2**40), seeded_small, seeded_small == 2**40 - 1

# a block or loop that runs the bounded loop again starts its second run
# from the first run's result, unless it resets the accumulator first
def each_re(s)
  n = 0
  [0, 4, 8].each do |o|
    i = 0
    while i < 4; n = (n << 8) | s.getbyte(o + i); i += 1; end
  end
  n
end
def times_re(s)
  n = 0
  3.times do |k|
    i = 0
    while i < 4; n = n * 256 + s.getbyte(k * 4 + i); i += 1; end
  end
  n
end
def loop_re(s)
  n = 0; k = 0
  loop do
    i = 0
    while i < 4; n = (n << 8) | s.getbyte(k + i); i += 1; end
    k += 4
    break if k == 12
  end
  n
end
def while_re(s)
  n = 0; k = 0
  while k < 12
    i = 0
    while i < 4; n = (n << 8) | s.getbyte(k + i); i += 1; end
    k += 4
  end
  n
end
def each_reset(s)
  r = []
  [0, 4, 8].each do |o|
    n = 0; i = 0
    while i < 4; n = (n << 8) | s.getbyte(o + i); i += 1; end
    r << n
  end
  r
end
def each_u16(s)
  r = []
  [0, 2].each do |o|
    n = 0; i = 0
    while i < 2; n = n * 256 + s.getbyte(o + i); i += 1; end
    r << n
  end
  r
end
ff = "\xff".b * 12
p each_re(ff), times_re(ff), loop_re(ff), while_re(ff)
p each_reset(ff), each_u16(ff), [0, 4].map { |o| u32(ff, o) }

# so does a begin whose rescue retries, a redo, or a proc called twice; a
# method's own rescue retries from its first line, past its reset, an
# ensure clause runs once, and a method object's call has locals of its own
def retry_re(s)
  n = 0; t = 0
  begin
    i = 0
    while i < 4; n = (n << 8) | s.getbyte(t * 4 + i); i += 1; end
    t += 1
    raise "again" if t < 3
  rescue RuntimeError
    retry
  end
  n
end
def retry_bare(s)
  n = 0; t = 0
  begin
    i = 0
    while i < 4; n = n * 256 + s.getbyte(t * 4 + i); i += 1; end
    t += 1
    raise "again" if t < 3
  rescue
    retry
  end
  n
end
def retry_def(s)
  n = 0; i = 0
  while i < 4; n = (n << 8) | s.getbyte($t * 4 + i); i += 1; end
  $t += 1
  raise "again" if $t < 3
  n
rescue RuntimeError
  retry
end
def retry_reset(s)
  t = 0; r = 0
  begin
    n = 0; i = 0
    while i < 4; n = (n << 8) | s.getbyte(t * 4 + i); i += 1; end
    r += n
    t += 1
    raise "again" if t < 3
  rescue RuntimeError
    retry
  end
  r
end
def redo_re(s)
  n = 0; again = true
  [0, 4].each do |o|
    i = 0
    while i < 4; n = (n << 8) | s.getbyte(o + i); i += 1; end
    if again then again = false; redo end
  end
  n
end
def redo_reset(s)
  r = []; again = true
  [0, 4].each do |o|
    n = 0; i = 0
    while i < 4; n = (n << 8) | s.getbyte(o + i); i += 1; end
    r << n
    if again then again = false; redo end
  end
  r
end
def in_ensure(s)
  n = 0
  begin
    s.bytesize
  ensure
    i = 0
    while i < 4; n = (n << 8) | s.getbyte(i); i += 1; end
  end
  n
end
def proc_twice(s)
  n = 0
  pr = proc do
    i = 0
    while i < 4; n = (n << 8) | s.getbyte(i); i += 1; end
  end
  pr.call; pr.call; pr.call
  n
end
def lambda_twice(s)
  n = 0
  la = -> { i = 0; while i < 4; n = n * 256 + s.getbyte(i); i += 1; end }
  la.(); la.(); la.()
  n
end
m32 = method(:u32)
$t = 0
p retry_re(ff), retry_bare(ff), retry_def(ff), retry_reset(ff)
p redo_re(ff), redo_reset(ff), in_ensure(ff), proc_twice(ff), lambda_twice(ff)
p m32.call(ff, 0), m32.call(ff, 4)

# the step reads the accumulator itself (a step of another local multiplies
# that local's value), a parenthesized step is the step, a literal limit
# past any budget gets no bound, and an outer loop that resets the
# accumulator before an inner reader leaves the reader bounded
def alias_step
  n = 0; m = 36028797018963968; i = 0
  while i < 1; n = m * 256 + 1; m = n; i += 1; end
  n
end
def paren8
  n = 0; i = 0
  while i < 8; n = (n * 256 + 255); i += 1; end
  n
end
def paren4(s)
  n = 0; i = 0
  while i < 4; n = (n * 256 + s.getbyte(i)); i += 1; end
  n
end
def paren_wide
  n = 0; i = 0
  while i < 4; n = ((n << 8) | 2**50); i += 1; end
  n
end
def huge_limit
  n = 0; i = 0
  while i <= 9223372036854775807; n = n * 256 + 1; i += 1; break; end
  n
end
def outer_reset(s)
  r = []; k = 0
  while k < 3
    n = 0; i = 0
    while i < 4; n = n * 256 + s.getbyte(k * 4 + i); i += 1; end
    r << n
    k += 1
  end
  r
end
p alias_step, paren8, paren4(ff), paren_wide, huge_limit, outer_reset(ff)
p byte_local("\xff" * 4), bytes_at("\x01\x02\x03\x04"), masked(-1)

# A parenthesized operand of the step is the step too, a loop around the
# reader may carry its value back through another local, and a local
# captured from around a block is shared by two fibers
def paren_operand
  n = 0; i = 0
  while i < 8; n = 256 * (n) + 255; i += 1; end
  m = 0; i = 0
  while i < 8; m = ((m) << 8) | 255; i += 1; end
  [n, m]
end
def outer_feedback
  n = m = 0; j = 0
  while j < 8
    i = 0
    while i < 1; n = m * 256 + 255; i += 1; end
    m = n
    j += 1
  end
  n
end
def two_fibers
  n = 0
  run = proc do
    n = 0
    Fiber.yield
    i = 0
    while i < 4; n = n * 256 + 255; i += 1; end
  end
  f1 = Fiber.new(&run)
  f2 = Fiber.new(&run)
  f1.resume; f2.resume
  f1.resume; f2.resume
  n
end
p paren_operand, outer_feedback, two_fibers

# a lambda that resets the counter during the loop runs the step more often
# than the limit says
def closure_reset
  n = 0
  i = 0
  t = 0
  reset = -> { i = 0 }
  while i < 4
    n = n * 256 + 255
    i += 1
    t += 1
    reset.call if t < 6
  end
  n
end

# a boxed operand that is a program object answers through its coerce, on
# the Bignum the accumulator grows into as on a machine integer
class Ten
  def coerce(other) = [other, 10]
end
def boxed_coerce
  b = [Ten.new, 1][0]
  n = 1
  i = 0
  while i < 9
    n = (n << 8) | b
    i += 1
  end
  m = 1
  i = 0
  while i < 1
    m = (m << 8) | b
    i += 1
  end
  [n, m]
end
p closure_reset, boxed_coerce
