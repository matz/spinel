# When NilClass defines a method sharing a builtin name on String, Integer, or
# Float (e.g. length, empty?, upcase, abs, zero?), calling it on a nullable
# receiver dispatches through NilClass at runtime and must widen the inferred
# result type when NilClass's return differs from the builtin's (or is nil
# against a non-nullable scalar), while keeping non-nullable locals and literals
# valid.
$g_nil_ret = false
$g_up_flip = false

class NilClass
  def length = "nil_len"
  def empty? = :nil_empty
  def upcase = 123
  def bytesize; end
  def size = 999
  def abs = "nil_abs"
  def zero? = :nil_zero
  def ord
    $g_nil_ret ? 42 : nil
  end
  def to_f
    $g_nil_ret ? 1.5 : nil
  end
  def downcase
    if $g_up_flip
      "NIL_DOWN"
    else
      $g_up_flip = true
      nil
    end
  end
  def succ = :nil_succ
  def to_s = 777
  def undump = "nil_undump"
  def slice(a, b) = [:nil_slice, a, b]
  def casecmp?(x) = false
  def gcdlcm(x) = [0, 0]
  def hash = "nil_hash"
  def nil? = :not_bool
  def +(x) = "nil_plus"
  def ==(x) = :nil_eq
  def eql?(x) = :nil_eql
  def ===(x) = :nil_eqq
  def quo(x) = "nil_quo"
  def start_with?(x) = [:nil_sw, x]
  def tr(a, b) = a ? a.length : -1
  def display = "nil_disp"
  def clamp(a, b) = :nil_clamp
end

class String
  def succ = :str_succ
end

def t_str_len(f)
  s = f ? "abc" : nil
  s.length
end

def t_str_nonnil
  s = "abc"
  [s.length, "abc".length, s.empty?, "abc".empty?, s.upcase, "abc".upcase]
end

def t_str_empty(f)
  s = f ? "abc" : nil
  s.empty?
end

def t_str_up(f)
  s = f ? "abc" : nil
  s.upcase
end

def t_str_bsize(f)
  s = f ? "abc" : nil
  s.bytesize
end

def t_str_size(f)
  s = f ? "abc" : nil
  s.size
end

def t_int_abs(f)
  n = f ? -5 : nil
  n.abs
end

def t_int_nonnil
  n = -5
  [n.abs, (-5).abs, n.zero?, 0.zero?, 5.clamp(0, 2.5)]
end

def t_flt_abs(f)
  x = f ? -1.5 : nil
  x.abs
end

def t_flt_nonnil
  x = -1.5
  [x.abs, (-1.5).abs, x.zero?, 0.0.zero?]
end

def t_arr_int_abs(a, i)
  a[i].abs
end

def t_int_zero(f)
  n = f ? 0 : nil
  n.zero?
end

def t_flt_zero(f)
  x = f ? 0.0 : nil
  x.zero?
end

def t_str_ord(f)
  s = f ? "A" : nil
  s.ord
end

def t_int_tof(f)
  n = f ? 3 : nil
  n.to_f
end

def t_str_down_chain(f)
  s = f ? "A" : nil
  r = s.downcase
  r.downcase
end

def t_str_succ(f)
  s = f ? "a" : nil
  s.succ
end

def t_str_tos(f)
  s = f ? "a" : nil
  s.to_s
end

def t_undump(f)
  s = f ? '"a"' : nil
  s.undump
end

def t_slice(f)
  s = f ? "abc" : nil
  s.slice(0, 2)
end

def t_casecmp(f)
  s = f ? "abc" : nil
  s.casecmp?("ABC")
end

def t_gcdlcm(f)
  n = f ? 6 : nil
  n.gcdlcm(4)
end

def t_int_hash(f)
  n = f ? 5 : nil
  n.hash
end

def t_int_plus(f)
  n = f ? 5 : nil
  n + 1
end

def t_int_eq(f)
  n = f ? 5 : nil
  n == 5
end

def t_int_nilp(f)
  n = f ? 5 : nil
  n.nil?
end

def t_flt_eql(f)
  x = f ? 1.5 : nil
  x.eql?(1.5)
end

def t_flt_eqq(f)
  x = f ? 1.5 : nil
  x === 1.5
end

def t_int_quo(f)
  n = f ? 5 : nil
  n.quo(2)
end

def t_param_sw(f)
  s = f ? "abc" : nil
  s.start_with?("a")
end

def t_param_tr(f, g)
  s = f ? "abc" : nil
  a = g ? "hello" : nil
  s.tr(a || "a", "x")
end

def t_param_tr_nil(f, g)
  s = f ? "abc" : nil
  a = g ? "hello" : nil
  return s.tr("a", "x") if f
  s.tr(a, "x")
end

def t_slice_nil_arg(fs, fn)
  s = fs ? "abc" : nil
  n = fn ? 1 : nil
  return s.slice(0, 1) if fs && !fn
  s.slice(n, 1)
end

def t_str_disp(f)
  s = f ? "D" : nil
  s.display
end

p [:str_len,    t_str_len(true),   t_str_len(false)]
p [:str_nonnil, t_str_nonnil]
p [:str_empty,  t_str_empty(true), t_str_empty(false)]
p [:str_up,     t_str_up(true),    t_str_up(false)]
p [:str_bsize,  t_str_bsize(true), t_str_bsize(false)]
p [:str_size,   t_str_size(true),  t_str_size(false)]
p [:int_abs,    t_int_abs(true),   t_int_abs(false)]
p [:int_nonnil, t_int_nonnil]
p [:flt_abs,    t_flt_abs(true),   t_flt_abs(false)]
p [:flt_nonnil, t_flt_nonnil]
p [:arr_abs,    t_arr_int_abs([-5], 0), t_arr_int_abs([-5], 5)]
p [:int_zero,   t_int_zero(true),  t_int_zero(false)]
p [:flt_zero,   t_flt_zero(true),  t_flt_zero(false)]
[false, true].each do |gv|
  $g_nil_ret = gv
  p [:str_ord, gv, t_str_ord(true), t_str_ord(false)]
  p [:int_tof, gv, t_int_tof(true), t_int_tof(false)]
end
$g_up_flip = false
p [:down_chain, t_str_down_chain(true), t_str_down_chain(false)]
p [:str_succ,   t_str_succ(true),       t_str_succ(false)]
p [:str_tos,    t_str_tos(true),        t_str_tos(false)]
p [:undump,     t_undump(true),         t_undump(false)]
p [:slice,      t_slice(true),          t_slice(false)]
p [:slice_narg, t_slice_nil_arg(true, true), t_slice_nil_arg(false, true), t_slice_nil_arg(false, false)]
p [:casecmp,    t_casecmp(true),        t_casecmp(false)]
p [:gcdlcm,     t_gcdlcm(true),         t_gcdlcm(false)]
p [:int_hash,   t_int_hash(true).is_a?(Integer), t_int_hash(false)]
p [:int_plus,   t_int_plus(true),       t_int_plus(false)]
p [:int_eq,     t_int_eq(true),         t_int_eq(false)]
p [:int_nilp,   t_int_nilp(true),       t_int_nilp(false)]
p [:flt_eql,    t_flt_eql(true),        t_flt_eql(false)]
p [:flt_eqq,    t_flt_eqq(true),        t_flt_eqq(false)]
p [:int_quo,    t_int_quo(true),        t_int_quo(false)]
p [:param_sw,   nil.start_with?(10),    t_param_sw(true), t_param_sw(false)]
p [:param_tr,   t_param_tr(true, true), t_param_tr(false, true), t_param_tr_nil(false, false), t_param_tr_nil(false, true)]
r_d1 = t_str_disp(true)
puts ""
p [:str_disp,   r_d1, t_str_disp(false)]
