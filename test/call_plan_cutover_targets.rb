# Regression coverage for call_plan / codegen_poly_plan cutover targets:
# 1. Yielding super into an aliased parent method (alias and alias_method).
# 2. Bare Kernel call inside instance_eval nested in a class with a yielding
#    method of the same name.
# 3. Statement-position, block-tail, and NilClass-reopened calls on
#    nil-or-object receivers (including private NilClass methods).
# 4. Builtin != super delegating via sited conversion plans
#    (emit_delegated_dispatch) and Comparable < / > / == / != delegating to
#    nullable and integer-only <=>.
# 5. Poly argument dispatch across user methods, proc forms, native bindings,
#    arity errors, Struct writers, and gathered splats.
# 6. Array and Hash subclasses with method_missing (memo invalidation on
#    comp_ty_edits).

require "stringio"

# 1. Yielding super into aliased parent methods
module YieldWrap
  def run_a(x) = super(x) { |v| yield(v * 10) }
  def run_b(x) = super(x) { |v| yield(v * 100) }
end

class YieldBase
  def real_a(x) = yield(x + 1)
  def real_b(x) = yield(x + 2)
  alias run_a real_a
  alias_method :run_b, :real_b
end

class YieldSub < YieldBase
  include YieldWrap
end

p YieldSub.new.run_a(3) { |v| v + 5 }
p YieldSub.new.run_b(3) { |v| v + 5 }

# 2. Bare Kernel call inside instance_eval when lexical class has a yielding def
class BlankTarget; end

class LexicalYield
  def format(*)
    yield :wrong if block_given?
    :lexical_format
  end

  def check
    BlankTarget.new.instance_eval { format("%s=%d", "k", 7) }
  end
end

p LexicalYield.new.check

# 3. Statement-position, block-tail, and NilClass-reopened calls on nil-or-object
class NilClass
  def cutover_tag(log)
    log << -1
    -1
  end

  private

  def cutover_secret
    -2
  end
end

class Box
  def initialize(v) = @v = v
  def v = @v
  def ==(other) = other.is_a?(Box) && @v == other.v
  def touch(log)
    log << @v
    @v
  end
  def cutover_tag(log)
    log << @v
    @v
  end
  def cutover_secret = @v
  def self.maybe(flag, v) = flag ? Box.new(v) : nil
end

def run_block
  yield
end

log = []
b1 = Box.maybe(ARGV.size == 0, 11)
b1.touch(log)
b2 = Box.maybe(ARGV.size > 0, 11)
b1.cutover_tag(log)
b2.cutover_tag(log)
p log
p run_block { Box.maybe(ARGV.size == 0, 11) == Box.new(11) }
p run_block { Box.maybe(ARGV.size > 0, 11) == Box.new(11) }
p begin
  b2.cutover_secret
rescue NoMethodError
  :private_nil_rejected
end

# 4. Builtin != super delegating via sited conversion plan (emit_delegated_dispatch)
#    and Comparable < / > / == / != delegating to <=> (nullable and integer-only)
class LeafNotEq
  def initialize(v) = @v = v
  def v = @v
  def ==(other) = other.is_a?(LeafNotEq) && @v == other.v
  def !=(other) = super
end

class IntNotEq
  def ==(other) = other == 1
  def !=(other) = super
end

p [LeafNotEq.new(2) != LeafNotEq.new(2), LeafNotEq.new(2) != LeafNotEq.new(3), LeafNotEq.new(2) != 2]
p [IntNotEq.new != 1, IntNotEq.new != 2]

class Score
  include Comparable
  def initialize(v) = @v = v
  def v = @v
  def <=>(other) = other.is_a?(Score) ? (@v <=> other.v) : nil
end

s1 = Score.new(1)
s2 = Score.new(2)
p [s1 < s2, s2 < s1, s2 > s1, s1 == Score.new(1), s1 == s2, s1 != Score.new(1), s1 != s2]

class Rank
  include Comparable
  def initialize(v, log)
    @v = v
    @log = log
  end
  def rank_val = @v
  def <=>(other)
    ov = other.rank_val
    @log << [@v, ov]
    ov < @v ? -1 : (ov > @v ? 1 : 0)
  end
end

rlog = []
r1 = Rank.new(1, rlog)
r2 = Rank.new(2, rlog)
p [r1 < r2, r2 < r1, r1 > r2, r1 == Rank.new(1, rlog), r1 == r2, r1 != Rank.new(1, rlog), r1 != r2, rlog]

# 5. Poly argument dispatch: user methods, proc forms, native bindings, arity,
#    Struct writers, and gathered splats
Pair = Struct.new(:x, :y)

class PolyA
  def apply(a, b = 10) = a + b
  def apply_blk(a) = yield(a + 1)
  def write(s) = s.size
  def x=(v); @x = v * 2; end
  def x = @x
end

class PolyB
  def apply(*nums) = nums.sum
  def apply_blk(a) = yield(a * 10)
end

class PolyZero
  def apply = 99
end

items = [PolyA.new, PolyB.new]
args = [3, 4]
p items.map { |it| it.apply(*args) }
p items.map { |it| it.apply_blk(5) { |v| v + 2 } }

arity_items = [PolyA.new, PolyZero.new]
p arity_items.map { |it|
  begin
    it.apply(3, 4)
  rescue ArgumentError
    :arity_error
  end
}

sio = StringIO.new
sinks = [sio, PolyA.new]
p sinks.map { |s| s.write("abc") }
p sio.string

writers = [Pair.new(0, 0), PolyA.new]
writers.each { |w| w.x = 5 }
p [writers[0].x, writers[1].x]

# 6. Array and Hash subclasses with method_missing (comp_ty_edits refresh)
class TaggedArray < Array
  def method_missing(m, *a)
    :"ary_#{m}_#{a.size}"
  end
end

class TaggedHash < Hash
  def method_missing(m, *a)
    :"hash_#{m}_#{a.size}"
  end
end

ta = TaggedArray.new
ta << 10
th = TaggedHash.new
th[:k] = 20
p [ta.size, ta.custom_call(1, 2), th[:k], th.other_call(:x)]
