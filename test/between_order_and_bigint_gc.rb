# spinel: int64
# frozen_string_literal: true
# Regression test for emit_call_identity_arms refactoring:
# - numeric & bigint `between?` evaluates bounds up front in Ruby order (including single-call
#   bounds and prelude-emitting `begin..rescue` expressions)
# - int-receiver with bigint bound GC-roots receiver across allocating bound evaluation
# - bigint `between?` does not eagerly convert/raise on a nullable `hi` when `self < lo`
# - Comparable#between?, object_id, hash, empty literal folds, Class#===

$log = []

def log_int(tag, val)
  $log << tag
  val
end

def log_big(tag, delta)
  $log << tag
  GC.start
  Array.new(100) { |i| "s#{i}" }
  GC.start
  10**25 + delta
end

# Single-observable-bound forms enter emit_between_arm directly (without emit_operands_in_order)
r1 = 5.between?(10, log_int("single_hi", 20))
r2 = 5.5.between?(10.5, log_int("single_fhi", 20.5))
r3 = 50.between?(1, log_big("single_ib_hi", 100))
r4 = (10**25 + 50).between?(10**25 + 100, log_big("single_bb_hi", 200))

# Prelude-emitting `begin..rescue` as hi must not hoist ahead of recv/lo
r5 = log_int("ord_r", 5).between?(log_int("ord_lo", 1), begin
  $log << "ord_hi"
  10
rescue
  20
end)

# Nullable hi must evaluate its side effects when `self < lo`, without raising;
# when `self >= lo`, nil raises ArgumentError
def log_maybe_nil(tag, flag)
  $log << tag
  flag ? 5 : nil
end
r6 = (10**25).between?(10**25 + 10, log_maybe_nil("big_nil_hi", false))
r7 = 5.between?(10, log_maybe_nil("int_nil_hi", false))
r7b = begin
  5.between?(1, log_maybe_nil("int_nil_hi_raise", false))
rescue ArgumentError
  "argerr"
end

# Safe-nav `&.between?` with nullable lo and begin..rescue recv/hi preserves order
lo_opt = (1 == 1) ? 1 : nil
r8 = (begin
  $log << "sn_r"
  5
rescue
  5
end)&.between?(lo_opt, begin
  $log << "sn_hi"
  10
rescue
  10
end)

# Nullable nil receiver evaluates both bounds before raising NoMethodError
nil_recv = (1 == 2) ? 5 : nil
r9 = begin
  nil_recv.between?(0, begin
    $log << "nilr_hi"
    10
  rescue
    20
  end)
rescue NoMethodError
  "nme"
end

puts "res=#{r1},#{r2},#{r3},#{r4},#{r5},#{r6},#{r7},#{r7b},#{r8},#{r9}"
puts "log=#{$log.join(',')}"

class Box
  include Comparable
  attr_reader :v
  def initialize(v)
    @v = v
  end
  def <=>(other)
    @v <=> other.v
  end
end

b1 = Box.new(5)
puts "cmp=#{b1.between?(Box.new(1), Box.new(10))},#{b1.between?(Box.new(6), Box.new(10))}"
puts "id=#{42.object_id == 42.object_id},#{b1.object_id == b1.object_id},#{nil.object_id == 4}"
puts "hash=#{42.hash == 42.hash},#{:sym.hash == :sym.hash},#{b1.hash == b1.hash}"
puts "empty=#{[].empty?},#{[].count},#{{}.empty?},#{{}.minmax.inspect},#{{}.is_a?(Hash)}"
puts "eq=#{Integer === 5},#{String === 'a'},#{NilClass === nil}"

# Exact int/float precision above 2^53 and NaN bounds (scalar and nullable)
opt_f = (1 == 1) ? 9007199254740992.0 : nil
opt_nan = (1 == 1) ? Float::NAN : nil
opt_i = (1 == 1) ? 9007199254740993 : nil
puts "prec=#{9007199254740993.between?(9007199254740992.0, 9007199254740992.0)}," \
     "#{9007199254740992.between?(9007199254740992.0, 9007199254740992.0)}," \
     "#{9007199254740991.between?(9007199254740992.0, 9007199254740992.0)}," \
     "#{9007199254740993.between?(opt_f, opt_f)}," \
     "#{9007199254740992.0.between?(9007199254740993, 9007199254740994)}," \
     "#{9007199254740992.0.between?(9007199254740991, 9007199254740992)}," \
     "#{9007199254740992.0.between?(0, 9007199254740991)}," \
     "#{9007199254740992.0.between?(0, 9007199254740993)}," \
     "#{9007199254740992.0.between?(0, opt_i)}," \
     "#{9007199254740992.0.between?(opt_i, 9007199254740994)}," \
     "#{9223372036854775807.between?(-Float::INFINITY, Float::INFINITY)}," \
     "#{(-9223372036854775808).between?(-Float::INFINITY, Float::INFINITY)}"
puts "nan_short=#{5.between?(10.0, Float::NAN)},#{5.between?(10.0, opt_nan)},#{5.0.between?(10.0, Float::NAN)}"
nan_res = []
nan_res << (begin; 5.between?(Float::NAN, 10.0); rescue ArgumentError => e; e.message; end)
nan_res << (begin; 5.between?(1.0, Float::NAN); rescue ArgumentError => e; e.message; end)
nan_res << (begin; 5.between?(opt_nan, 10.0); rescue ArgumentError => e; e.message; end)
nan_res << (begin; 5.between?(1.0, opt_nan); rescue ArgumentError => e; e.message; end)
nan_res << (begin; 5.0.between?(Float::NAN, 10.0); rescue ArgumentError => e; e.message; end)
nan_res << (begin; 5.0.between?(opt_nan, 10.0); rescue ArgumentError => e; e.message; end)
nan_res << (begin; Float::NAN.between?(1, 10); rescue ArgumentError => e; e.message; end)
nan_res << (begin; Float::NAN.between?(opt_i, 9007199254740994); rescue ArgumentError => e; e.message; end)
nan_res << (begin; Float::NAN.between?(1.0, 10.0); rescue ArgumentError => e; e.message; end)
puts "nan_err=#{nan_res.join('|')}"
