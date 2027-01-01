# Regression tests for unified 0-arg & N-arg poly resolution (Phase 4A):
# - 0-arg & N-arg user methods, readers, Struct []=, and Object/root defaults
# - ct_top_chain top-level def + Object undef on boxed receiver
# - Symbol kwargs, **kw splats, wr_empty ([] / {}), and positional splats
#   alongside incompatible dropped arms (PAF_DROP)
# - 0-arg & N-arg class-value arms + boxed dispatch targets (ct_emitted / CPOLY_TARGETS)

class BoxA
  attr_reader :tag
  attr_accessor :buf
  def initialize(t)
    @tag = t
    @buf = nil
  end
  def run0 = "A0:#{@tag}"
  def run_kw(x, mode: :fast) = "A:#{x}:#{mode}"
  def take_splat(a, *rest, mode: :d) = [:a_splat, a, rest, mode]
  def self.cls_ping0 = "BoxA.cls0"
  def self.cls_ping(x) = "BoxA.cls:#{x}"
end

class BoxB
  def tag = "B_tag"
  def buf = @buf
  def buf=(v)
    @buf = [:custom, v]
  end
  def run0 = "B0"
  def run_kw(x, mode: :slow) = "B:#{x}:#{mode}"
  # Called directly with String mode: below, while poly call passes Integer mode:
  # on [BoxA.new("ok"), 1][0] -> BoxB's arm is dropped by cplan_arm_args_fit (PAF_DROP).
  def take_splat(a, b, mode: "d") = "B:#{a.length}:#{b}:#{mode.upcase}"
  def self.cls_ping0 = "BoxB.cls0"
  def self.cls_ping(x) = "BoxB.cls:#{x}"
end

class Object
  def obj_default0 = "obj0:#{self.class}"
  def obj_default_n(x) = "objn:#{self.class}:#{x}"
end

def top_chain_fn(x) = "top:#{x}"

Pair = Struct.new(:x, :y)

items = [BoxA.new("one"), BoxB.new]
p [:tag0, items.map(&:tag)]
p [:run0, items.map(&:run0)]

h = { mode: :turbo }
p [:kw_lit, items.map { |o| o.run_kw(5, mode: :custom) }]
p [:kw_ds, items.map { |o| o.run_kw(6, **h) }]

# Direct call establishes String type on BoxB#take_splat's `a` and `mode:` params:
p [:direct_b, BoxB.new.take_splat("hello", 2, mode: "ok")]

# Splat + keyword into BoxA#take_splat(a, *rest, mode:) while BoxB#take_splat(a, b, mode:)
# has String-typed `mode:` (PAF_DROP when called with Integer mode: 99 on [BoxA, 1]):
xs = [2, 3]
box_only_a = [BoxA.new("ok"), 1]
p [:splat_a, box_only_a[0].take_splat(1, *xs, mode: 99)]

# wr_empty: attr_accessor vs custom writer receiving [] and {}
items.each { |o| o.buf = [] }
p [:wr_empty_arr, items.map(&:buf)]
items.each { |o| o.buf = {} }
p [:wr_empty_hash, items.map(&:buf)]

# Struct []= arm in poly dispatch alongside Hash
containers = [Pair.new(1, 2), { x: 10 }]
containers.each { |c| c[:x] = 99 }
p [:struct_aset, containers[0].x, containers[1][:x]]

# 0-arg and N-arg class-value arms in boxed dispatch
clss = [BoxA, BoxB]
p [:cls_ping0, clss.map(&:cls_ping0)]
p [:cls_ping, clss.map { |k| k.cls_ping(7) }]

# Object defaults on boxed receivers
mixed = [BoxA.new("m"), 42]
p [:obj_def0, mixed.map(&:obj_default0)]
p [:obj_def_n, mixed.map { |o| o.obj_default_n(9) }]

# ct_top_chain: top-level def + Object undef called on boxed receiver before/after undef
recv_top = [BoxA.new("t"), 1][0]
p [:top_before, recv_top.send(:top_chain_fn, 11)]
class Object
  undef top_chain_fn
end
p [:top_after, (recv_top.send(:top_chain_fn, 12) rescue :nomethod)]
