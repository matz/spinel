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

# Nullable hi must NOT raise TypeError when `self < lo`
maybe_nil = (1 == 2) ? 5 : nil
r6 = (10**25).between?(10**25 + 10, maybe_nil)

puts "res=#{r1},#{r2},#{r3},#{r4},#{r5},#{r6}"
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
