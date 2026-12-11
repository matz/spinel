# Regression tests for singleton accessor dispatch edge cases in isolation:
# 1. `def self.source` without any singleton attr_reader :source preserves Regexp#source.
# 2. `class << self; attr_accessor :name` without any instance #name preserves
#    Module#name (named & anonymous), Symbol#name, and Encoding#name.
# 3. Wrong arity on singleton readers and writers raises ArgumentError (after visibility
#    and after evaluating arguments).
# 4. Singleton `undef_method` / `undef` / `remove_method` on base and subclasses.
# 5. Protected singleton accessors work inside the class hierarchy and raise outside.

# --- 1. def self.source vs Regexp#source ---
class SrcOnly
  def self.source
    "SrcOnly"
  end
end

def read_source(x)
  x.source
end

p [:src_only, read_source(SrcOnly), read_source(/abc/)]
src_arr = [SrcOnly, /xyz/]
p [:src_nonlocal, src_arr[0].source, src_arr[1].source]

# --- 2. class << self; attr_accessor :name vs Module#name / Symbol#name / Encoding#name ---
class CustomNamed
  class << self
    attr_accessor :name
  end
  @name = "custom"
end

def read_name(x)
  x.name
end

anon_cls = Class.new
p [:name_poly, read_name(CustomNamed), read_name(String), read_name(anon_cls), read_name(:sym), read_name(Encoding::UTF_8)]
p [:name_ty_cls, [CustomNamed, String, anon_cls].map { |k| k.name }]

def read_name_bad_arity(x)
  x.name(123)
end

[CustomNamed, String, :sym].each do |v|
  begin
    read_name_bad_arity(v)
  rescue => e
    tag = v.is_a?(Class) ? v.to_s : v.class.to_s
    p [:name_arity, tag, e.class, e.message.include?("wrong number")]
  end
end

# --- 3. Wrong arity on singleton readers and writers ---
class AritySg
  class << self
    attr_accessor :lbl
  end
  @lbl = "hi"
end

class ArityPrivSg
  class << self
    attr_reader :lbl
    private :lbl
  end
  @lbl = "priv"
end

class ArityInst
  def lbl(x = 1)
    x
  end

  def lbl=(v)
    v
  end
end

def call_lbl_1(x, v); x.lbl(v); end
def call_lbl_kw(x); x.lbl(a: 1); end
def call_lbl_w0(x); x.send(:lbl=); end
def call_lbl_w2(x, a, b); x.send(:lbl=, a, b); end
def call_lbl_w1(x, v); x.send(:lbl=, v); end

ticks = 0
begin
  call_lbl_1([AritySg, ArityInst.new][0], (ticks += 1; 123))
rescue => e
  p [:arity_r1, e.class, e.message.include?("wrong number"), ticks]
end
p [:arity_r1_inst, call_lbl_1([AritySg, ArityInst.new][1], 99)]

begin
  call_lbl_kw([AritySg, ArityInst.new][0])
rescue => e
  p [:arity_rkw, e.class, e.message.include?("wrong number")]
end

begin
  call_lbl_w0([AritySg, ArityInst.new][0])
rescue => e
  p [:arity_w0, e.class, e.message.include?("wrong number")]
end

wticks = 0
begin
  call_lbl_w2([AritySg, ArityInst.new][0], (wticks += 1; 1), (wticks += 1; 2))
rescue => e
  p [:arity_w2, e.class, e.message.include?("wrong number"), wticks]
end
p [:arity_w1_ok, call_lbl_w1([AritySg, ArityInst.new][0], "set"), AritySg.lbl]

begin
  call_lbl_1([ArityPrivSg, ArityInst.new][0], 123)
rescue => e
  p [:arity_priv_first, e.class, e.message.include?("private")]
end

# Subclass singleton attr_reader overrides inherited def self.arity_m(x) even at wrong arity
class SuperMethod
  def self.arity_m(x)
    x * 2
  end
end

class SubSgOverride < SuperMethod
  class << self
    attr_reader :arity_m
  end
  @arity_m = "sub"
end

def call_arity_m(x)
  x.arity_m(5)
end

p [:arity_super, call_arity_m([SuperMethod, SubSgOverride][0])]
begin
  call_arity_m([SuperMethod, SubSgOverride][1])
rescue => e
  p [:arity_sub_override, e.class, e.message.include?("wrong number")]
end

# --- 4. Singleton undef_method, undef, and remove_method ---
class TagBase
  class << self
    attr_accessor :tag
  end
  @tag = "b"
end

class TagSubUndef < TagBase
  class << self
    undef_method :tag
  end
  def self.peek_tag
    @tag
  end
end

class TagGrand < TagSubUndef
end

class TagReDecl < TagSubUndef
  class << self
    attr_reader :tag
  end
  @tag = "redecl"
end

class TagSubUndefKw < TagBase
  class << self
    undef tag
  end
end

class TagSubUndefWriter < TagBase
  class << self
    undef_method :tag=
  end
  @tag = "ro"
end

class TagSubRemove < TagBase
  class << self
    attr_reader :tag
    remove_method :tag
  end
  @tag = "rem_inh"
end

class TagBaseRemoved
  class << self
    attr_reader :tag
    remove_method :tag
  end
  @tag = "gone"
end

def read_tag(x); x.tag; end
def write_tag(x, v); x.tag = v; end

p [:tag_ok, read_tag([TagBase, TagSubUndef, TagGrand, TagReDecl, TagSubUndefKw, TagSubUndefWriter, TagSubRemove, TagBaseRemoved][0]),
   read_tag([TagBase, TagReDecl][1]),
   read_tag([TagBase, TagSubUndefWriter][1]),
   read_tag([TagBase, TagSubRemove][1])]

[TagSubUndef, TagGrand, TagSubUndefKw, TagBaseRemoved].each do |k|
  begin
    read_tag([TagBase, k][1])
  rescue => e
    p [:tag_undef_err, k, e.class]
  end
end

p [:tag_resp, TagBase.respond_to?(:tag), TagSubUndef.respond_to?(:tag), TagGrand.respond_to?(:tag),
   TagReDecl.respond_to?(:tag), TagSubRemove.respond_to?(:tag), TagBaseRemoved.respond_to?(:tag)]

# Writer still works when only reader was undeffed; writer raises when writer was undeffed
p [:tag_wr_ok, write_tag([TagBase, TagSubUndef][1], "w_sub"), TagSubUndef.peek_tag]
begin
  write_tag([TagBase, TagSubUndefWriter][1], "nope")
rescue => e
  p [:tag_wr_undef, e.class]
end

# --- 5. Protected singleton accessors inside vs outside ---
class ProtSg
  class << self
    attr_accessor :plbl
    protected :plbl, :plbl=
  end
  @plbl = "prot"

  def self.read_other(other)
    other.plbl
  end

  def self.write_other(other, v)
    other.plbl = v
  end
end

class ProtSub < ProtSg
  @plbl = "psub"
end

class ProtInst
  def plbl; "inst"; end
  def plbl=(v); v; end
end

def ext_plbl(x); x.plbl; end
def ext_plbl_w(x, v); x.plbl = v; end

begin
  ext_plbl([ProtSg, ProtInst.new][0])
rescue => e
  p [:prot_ext_r, e.class]
end
begin
  ext_plbl_w([ProtSg, ProtInst.new][0], "x")
rescue => e
  p [:prot_ext_w, e.class]
end
p [:prot_int, ProtSg.read_other([ProtSg, ProtInst.new][0]),
   ProtSg.read_other([ProtSub, ProtInst.new][0]),
   ProtSg.write_other([ProtSub, ProtInst.new][0], "updated"),
   ProtSub.read_other(ProtSub)]

# --- 6. Calls before vs after singleton remove_method / undef_method ---
class LaterRemoved
  class << self
    attr_reader :val
  end
  @val = "alive"
end

class LaterPeer
  class << self
    attr_reader :val
  end
  @val = "peer"
end

p [:before_rm, LaterRemoved.val, LaterRemoved.respond_to?(:val), [LaterRemoved, LaterPeer][0].val]

class << LaterRemoved
  remove_method :val
end

begin
  LaterRemoved.val
rescue => e
  p [:after_rm_direct, e.class, LaterRemoved.respond_to?(:val)]
end

begin
  [LaterRemoved, LaterPeer][0].val
rescue => e
  p [:after_rm_poly, e.class]
end

class LaterSubUndef < LaterPeer
  @val = "sub_alive"
end

p [:before_undef, LaterSubUndef.val, LaterSubUndef.respond_to?(:val)]

class << LaterSubUndef
  undef_method :val
end

begin
  LaterSubUndef.val
rescue => e
  p [:after_undef, e.class, LaterSubUndef.respond_to?(:val)]
end

# Removing a subclass singleton attr_reader exposes an inherited `def self.m`
class BaseDefTag
  def self.dtag
    "base_def"
  end
end

class SubRmAttrToDef < BaseDefTag
  class << self
    attr_reader :dtag
    remove_method :dtag
  end
  @dtag = "sub_attr"
end

def read_dtag(x); x.dtag; end
p [:rm_to_def, SubRmAttrToDef.dtag, read_dtag([BaseDefTag, SubRmAttrToDef][1])]

# --- 7. Staged &block side effect evaluated once on sg accessor and builtin Class default ---
class BlkYielder
  def self.blk_op
    yield 10
  end
end

class BlkSgAttr
  class << self
    attr_reader :blk_op
  end
  @blk_op = "sg_val"
end

class BlkInspectYielder
  def self.inspect
    yield "ins"
  end
end

blk_ticks = 0
make_blk = -> { blk_ticks += 1; ->(v) { "y:#{v}" } }

def call_blk_op(k, mk)
  k.blk_op(&mk.call)
end

def call_blk_inspect(k, mk)
  k.inspect(&mk.call)
end

p [:blk_sg_once, call_blk_op([BlkYielder, BlkSgAttr][0], make_blk), blk_ticks,
   call_blk_op([BlkYielder, BlkSgAttr][1], make_blk), blk_ticks]
p [:blk_builtin_once, call_blk_inspect([BlkInspectYielder, String][0], make_blk), blk_ticks,
   call_blk_inspect([BlkInspectYielder, String][1], make_blk), blk_ticks]

# --- 8. 1-keyword setter call on singleton attr_writer vs inherited def self.kwlbl= ---
class KwSetBase
  def self.kwlbl=(a:)
    "base:#{a}"
  end
end

class KwSetSub < KwSetBase
  class << self
    attr_accessor :kwlbl
  end
end

def call_kw_set(k)
  k.send(:kwlbl=, a: 42)
end

p [:kw_set, call_kw_set([KwSetBase, KwSetSub][0]), call_kw_set([KwSetBase, KwSetSub][1]), KwSetSub.kwlbl]

# --- 9. Method-body call before singleton undef_method uses execution window ---
class EarlyWinSg
  class << self
    attr_reader :ewin
  end
  @ewin = "before_undef"
end

class EarlyWinInst
  def ewin
    "inst_ewin"
  end
end

def read_ewin(x)
  x.ewin
end

p [:early_win, read_ewin([EarlyWinSg, EarlyWinInst.new][0]), read_ewin([EarlyWinSg, EarlyWinInst.new][1])]

class << EarlyWinSg
  undef_method :ewin
end

# --- 10. Keyword-hash setter widens boxed result to poly beside int-returning instance setter ---
class KwPolySg
  class << self
    attr_accessor :kwp
  end
end

class KwPolyInst
  def kwp=(v)
    7
  end
end

def send_kwp(x)
  x.send(:kwp=, a: 9)
end

p [:kw_poly_widen, send_kwp([KwPolySg, KwPolyInst.new][0]), send_kwp([KwPolySg, KwPolyInst.new][1]), KwPolySg.kwp]

# --- 11. Removing the only singleton reader for a name emits valid C and raises NoMethodError ---
class SoleRemovedSg
  class << self
    attr_reader :sole_rm
  end
  @sole_rm = "gone"
end

class << SoleRemovedSg
  remove_method :sole_rm
end

sole_cls = [SoleRemovedSg, String][0]
begin
  sole_cls.sole_rm
rescue => e
  p [:sole_rm_clsval, e.class]
end

# --- 12. Removed singleton reader evaluates &block argument once before NoMethodError ---
rm_blk_n = 0
begin
  SoleRemovedSg.sole_rm(&(rm_blk_n += 1; nil))
rescue => e
  p [:sole_rm_blk, e.class, rm_blk_n]
end

# --- 13. Method-body singleton_methods(false) before vs after later remove_method ---
class ProbeRmSg
  singleton_class.attr_reader :probe_lbl
end

def probe_rm_before
  ProbeRmSg.singleton_methods(false).include?(:probe_lbl)
end

def probe_rm_after
  ProbeRmSg.singleton_methods(false).include?(:probe_lbl)
end

p [:probe_rm_before, probe_rm_before]

class ProbeRmSg
  class << self
    remove_method :probe_lbl
  end
end

p [:probe_rm_after, probe_rm_after]

# --- 14. Keyword hash temp for singleton setter stays GC-rooted across &block eval ---
class KwGcSg
  class << self
    attr_accessor :kwgc
  end
end

class KwGcInst
  def kwgc=(v)
    v
  end
end

def send_kwgc(x)
  x.send(:kwgc=, a: 1, b: "keep_me", &(GC.start; nil))
end

p [:kw_gc_root, send_kwgc([KwGcSg, KwGcInst.new][0]), KwGcSg.kwgc]
