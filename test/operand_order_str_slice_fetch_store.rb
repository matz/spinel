# Operand-order consolidation regression cases:
# 1. Nullable String slice with held local index rebound by later arg and
#    optional-int Range end with a prelude.
# 2. Hash#store / Hash#[]= where key rebinds receiver ahead of effectful value.
# 3. String#[]= / String#insert / String#slice! argument order with order_plan.

def maybe_str(flag)
  flag ? "abcdef" : nil
end

def maybe_int(flag, n)
  flag ? n : nil
end

def test_nullable_str_slice
  s = maybe_str(true)
  x = 1
  r1 = s[x, (x = 3; 2)]
  p [:slice_rebind, r1, x]

  log = []
  r2 = (log << :r; maybe_str(true))[maybe_int(true, [log << :lo, 1].last)..maybe_int(true, [log << :hi, 3].last)]
  p [:slice_opt_range, r2, log]

  # RS_HANDLE String local held via str_hold_operands (offset: nil forces fallback)
  fmt = +"C"
  r3 = begin
    maybe_str(true).unpack1(fmt, offset: (fmt = +"a"; nil))
  rescue TypeError
    :type_error
  end
  p [:unpack_nil_offset, r3, fmt]

  fmt2 = +"C"
  r3b = maybe_str(true).unpack1(fmt2, offset: (fmt2 = +"a"; 1))
  p [:unpack_rebind, r3b, fmt2]

  # Range literal with nil end rebinding left local on nullable receiver
  rx = 2
  r4 = maybe_str(true)[rx..(rx = 5; nil)]
  p [:slice_nil_end, r4, rx]
end

def test_store_recv_rebound
  log = []
  h1 = { a: 0, b: 0 }
  h2 = { a: 0, b: 0 }
  h = h1
  h.store((log << :k; h = h2; :a), (log << :v; 42))
  p [:store_rebind, h1[:a], h2[:a], log]

  log.clear
  h = h1
  h[(log << :k2; h = h2; :b)] = (log << :v2; 99)
  p [:aset_rebind, h1[:b], h2[:b], log]

  # String receiver rebound by key ahead of effectful value
  log.clear
  s1 = +"abcd"
  s2 = +"wxyz"
  s = s1
  s[(log << :sk; s = s2; 1)] = (log << :sv; "X")
  p [:str_recv_rebind, s1, s2, log]
end

class MutIdx
  def to_int
    $re_mut = /z/
    0
  end
end

class IdxHolder
  attr_reader :i
  def initialize(i)
    @i = i
  end
end

$reopen_arr = [10, 20]
class Integer
  def pair_with_default(x = ($reopen_arr[0] = 99; [1]))
    [self, x]
  end
end

def test_str_mut_order
  s = +"abcdef"
  i = 1
  s[i, (i = 4; 2)] = "XY"
  p [:str_aset, s, i]

  s2 = +"hello"
  j = 1
  s2.insert(j, (j = 3; "!"))
  p [:str_insert, s2, j]

  s3 = +"abcdef"
  k = 1
  removed = s3.slice!(k, (k = 4; 2))
  p [:str_slice_bang, removed, s3, k]

  # to_int conversion in second arg mutating pattern global
  holder = IdxHolder.new(MutIdx.new)
  $re_mut = /b/
  s4 = +"abc"
  p [:slice_re_to_int, s4.slice!($re_mut, holder.i), s4]

  $re_mut = /b/
  s5 = +"abc"
  s5[$re_mut, holder.i] = "Q"
  p [:aset_re_to_int, s5]

  # Reopened method default mutating mutable receiver read
  p [:reopen_default, $reopen_arr[0].pair_with_default, $reopen_arr[0]]
end

test_nullable_str_slice
test_store_recv_rebound
test_str_mut_order
