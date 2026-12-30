# spinel: not-cruby -- an open or nil-ended Range enumerator stays out of the eager to_a route for slice_after/slice_before and raises NotImplementedError instead of RangeError or TypeError before iteration, where CRuby returns an Enumerator
hi_nil = nil
lo_nil = nil
maybe_nil = ARGV.size == 0 ? nil : 3
r_nil = (1..nil)
r_maybe = (1..maybe_nil)
r_beg = (nil..3)
b_masgn = 5
_a1, b_masgn = 1, nil
b_cond_masgn = 5
if ARGV.empty?
  _a2, b_cond_masgn = 1, nil
end
r_multi = (1..4)
r_multi = (1..nil) if ARGV.empty?
def param_mixed_sa(r)
  r.each.slice_after(2)
end
def param_mixed_sb(r)
  r.each.slice_before(2)
end
def make_open_nil
  1..nil
end
$open_gv_nil = (1..nil)
OPEN_CR_NIL = (1..nil)
class OpenRangeBox
  @@r = (1..nil)
  def initialize
    @r = (1..nil)
  end
  def ivar_sa
    @r.each.slice_after(2)
  end
  def cvar_sa
    @@r.each.slice_after(2)
  end
end
open_box = OpenRangeBox.new
def param_meth_sa(r)
  r.each.slice_after(2)
end
def param_alias_sa(r)
  r.each.slice_after(2)
end
alias param_alias_sa_a param_alias_sa
class SliceSetterPat
  def initialize(val = nil)
    @val = val
  end
  def foo
    @val
  end
  def foo=(r)
    r.each.slice_after(2)
  end
end
ssp1 = SliceSetterPat.new(1..4)
ssp2 = SliceSetterPat.new(nil)
ssp3 = SliceSetterPat.new(nil)
[
  ["1.. each slice_after", -> { (1..).each.slice_after(2) }],
  ["1..nil each slice_after", -> { (1..nil).each.slice_after(2) }],
  ["1..hi_nil each slice_after", -> { (1..hi_nil).each.slice_after(2) }],
  ["1..maybe_nil each slice_after", -> { (1..maybe_nil).each.slice_after(2) }],
  ["1..cond each slice_after", -> { (1..(ARGV.size == 0 ? nil : 3)).each.slice_after(2) }],
  ["1..begin rescue nil", -> { (1..(begin; raise "x"; 3; rescue; nil; end)).each.slice_after(2) }],
  ["1..begin else nil", -> { (1..(begin; 3; rescue; 4; else; nil; end)).each.slice_after(2) }],
  ["1..b_masgn each slice_after", -> { (1..b_masgn).each.slice_after(2) }],
  ["1..b_cond_masgn each slice_after", -> { (1..b_cond_masgn).each.slice_after(2) }],
  ["..3 each slice_before", -> { (..3).each.slice_before(2) }],
  ["nil..3 each slice_before", -> { (nil..3).each.slice_before(2) }],
  ["lo_nil..3 each slice_before", -> { (lo_nil..3).each.slice_before(2) }],
  ["1..nil each_slice slice_after", -> { (1..nil).each_slice(2).slice_after([1, 2]) }],
  ["nil..3 each_slice slice_before", -> { (nil..3).each_slice(2).slice_before([1, 2]) }],
  ["r_nil each slice_after", -> { r_nil.each.slice_after(2) }],
  ["r_maybe each slice_after", -> { r_maybe.each.slice_after(2) }],
  ["r_beg each slice_before", -> { r_beg.each.slice_before(2) }],
  ["r_maybe each_slice slice_after", -> { r_maybe.each_slice(2).slice_after([1, 2]) }],
  ["1..Inf each slice_after", -> { (1..Float::INFINITY).each.slice_after(2) }],
  ["param mixed bounded slice_after", -> { param_mixed_sa(1..4) }],
  ["param mixed nil-end slice_after", -> { param_mixed_sa(1..nil) }],
  ["param mixed bounded slice_before", -> { param_mixed_sb(1..4) }],
  ["param mixed nil-begin slice_before", -> { param_mixed_sb(nil..3) }],
  ["r_multi each slice_after", -> { r_multi.each.slice_after(2) }],
  ["Range.new(1, nil) slice_after", -> { Range.new(1, nil).each.slice_after(2) }],
  ["make_open_nil slice_after", -> { make_open_nil.each.slice_after(2) }],
  ["$open_gv_nil slice_after", -> { $open_gv_nil.each.slice_after(2) }],
  ["OPEN_CR_NIL slice_after", -> { OPEN_CR_NIL.each.slice_after(2) }],
  ["@r slice_after", -> { open_box.ivar_sa }],
  ["@@r slice_after", -> { open_box.cvar_sa }],
  ["case open slice_after", -> { (case ARGV.size; when 0 then 1..nil; else 1..4; end).each.slice_after(2) }],
  ["method(:param_meth_sa) bounded", -> { param_meth_sa(1..4) }],
  ["method(:param_meth_sa) open", -> { method(:param_meth_sa).call(1..nil) }],
  ["alias param_alias_sa bounded", -> { param_alias_sa(1..4) }],
  ["alias param_alias_sa open", -> { param_alias_sa_a(1..nil) }],
  ["setter bounded slice_after", -> { ssp1.foo = (1..4) }],
  ["setter ||= open slice_after", -> { ssp2.foo ||= (1..nil) }],
  ["setter &&= open slice_after", -> { ssp1.foo &&= (1..nil) }],
  ["setter masgn open slice_after", -> { ssp3.foo, _ = (1..nil), 0 }],
].each do |label, fn|
  begin
    fn.call
    p [label, :ok]
  rescue NotImplementedError => ex
    p [label, ex.class]
  end
end
