# A singleton override delegates to its parent on #dup or before the singleton
# definition runs. When either side returns nil (or a nullable scalar/object)
# and the other returns a non-nullable scalar or value-type candidate, analysis
# must preserve nilness (boxing scalars, propagating ret_nullable_int, and
# propagating ret_obj_may_nil) rather than coercing nil to 0/0.0/{0} or
# dereferencing NULL.
class Val
  attr_reader :x
  def initialize(x) = (@x = x)
end

class ValOnly
  attr_reader :x
  def initialize(x) = (@x = x)
end

class HeapObj
  attr_accessor :x
  def initialize(x) = (@x = x)
end

class Base
  def bar_int = 42
  def bar_flt = 1.5
  def bar_bool = true
  def bar_val = Val.new(7)
  def bar_str = "hi"
  def bar_nil_int; end
  def bar_nil_flt; end
  def bar_nil_val; end
  def bar_nil_val_only; end
  def bar_nil_heap; end
  def bar_nil_str; end
  def maybe_int(f) = f ? 1 : nil
  def maybe_flt(f) = f ? 1.5 : nil
  def early_int = 11
  def early_nil; end
end

sg = Base.new
p [:early_before, sg.early_int, sg.early_nil]

def sg.bar_int; end
def sg.bar_flt; end
def sg.bar_bool; end
def sg.bar_val; end
def sg.bar_str; end
def sg.bar_nil_int = 99
def sg.bar_nil_flt = 2.5
def sg.bar_nil_val = Val.new(8)
def sg.bar_nil_val_only = ValOnly.new(8)
def sg.bar_nil_heap = HeapObj.new(9)
def sg.bar_nil_str = "ok"
def sg.maybe_int(f) = 42
def sg.maybe_flt(f) = 9.5
def sg.early_int; end
def sg.early_nil = 77

d = sg.dup
p [:int, Base.new.bar_int, sg.bar_int, d.bar_int]
p [:flt, Base.new.bar_flt, sg.bar_flt, d.bar_flt]
p [:bool, Base.new.bar_bool, sg.bar_bool, d.bar_bool]
p [:val, Base.new.bar_val&.x, sg.bar_val&.x, d.bar_val&.x]
p [:str, Base.new.bar_str, sg.bar_str, d.bar_str]
p [:nil_int, Base.new.bar_nil_int, sg.bar_nil_int, d.bar_nil_int]
p [:nil_flt, Base.new.bar_nil_flt, sg.bar_nil_flt, d.bar_nil_flt]
p [:nil_val, Base.new.bar_nil_val&.x, sg.bar_nil_val&.x, d.bar_nil_val&.x]
p [:nil_val_only, sg.bar_nil_val_only&.x, d.bar_nil_val_only&.x, sg.bar_nil_val_only.nil?, d.bar_nil_val_only.nil?]
heap_err = begin; d.bar_nil_heap.x; rescue NoMethodError; :nme; end
p [:nil_heap, sg.bar_nil_heap.x, heap_err]
p [:nil_str, Base.new.bar_nil_str, sg.bar_nil_str, d.bar_nil_str]
p [:maybe_int, Base.new.maybe_int(false), sg.maybe_int(false), d.maybe_int(false), d.maybe_int(true)]
p [:maybe_flt, Base.new.maybe_flt(false), sg.maybe_flt(false), d.maybe_flt(false), d.maybe_flt(true)]
p [:early_after, sg.early_int, d.early_int, sg.early_nil, d.early_nil]
