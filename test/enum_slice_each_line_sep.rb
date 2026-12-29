# String#each_line with an explicit separator or chomp: is a finite source
# for slice_after and slice_before with a pattern, and a bounded Range
# literal (or local) keeps the finite route.
p "a|b|c".each_line("|").slice_after(/b/).to_a
p "a|b|c".each_line("|").slice_before(/b/).to_a
p "a|b|c".each_line("|", chomp: true).slice_after("b").to_a
p "a|b|c".each_line("|", chomp: true).slice_before("b").to_a
p "a\nb\nc\n".each_line(chomp: true).slice_after("b").to_a
p "a\n\nb\n\nc".each_line("").slice_after(/b/).to_a
p "a|b|c".each_line(nil).slice_after(/b/).to_a
sep = "|"
p "a|b|c".each_line(sep).slice_after(/b/).to_a
e = "a|b|c".each_line("|")
p e.slice_after(/b/).to_a
p "a|b|c".each_line("|").each_slice(2).slice_after(["a|", "b|"]).to_a
p "a|b|c".each_line("|").each_with_index.slice_after { |(_, i)| i == 1 }.to_a
r = (1..6)
p r.each.slice_after(3).to_a
p ((1..6)).each.slice_before(3).to_a

def slice_range_param(r)
  r.each.slice_after(2).to_a
end
p slice_range_param(1..4)

module SliceDeepM
  module A
    V = 2
  end
end
def slice_deep_m(x)
  SliceDeepM
end
p (1..3).each.slice_after(slice_deep_m(1)::A::V).to_a
p (1..3).each.slice_before(slice_deep_m(1)::A::V).to_a

n_dyn = 6
r_dyn = (1..n_dyn)
p r_dyn.each.slice_after(3).to_a
p r_dyn.each_slice(2).slice_after([1, 2]).to_a
e_dyn = r_dyn.each
p e_dyn.slice_after(3).to_a

lo_nil = nil
begin
  p (lo_nil..nil).take_while { |k| k >= 0 }
rescue TypeError => ex
  p [ex.class, ex.message]
end
lo_one = 1
p (lo_one..nil).take_while { |k| k < 4 }

n_op = 5
n_op += 1
p (1..n_op).each_slice(2).slice_after([1, 2]).to_a
p (1..(begin; 3; rescue; 4; end)).each.slice_after(2).to_a
p (1..(begin; 3; rescue; 4; else; 5; end)).each.slice_after(2).to_a

def slice_mixed_after_block(r)
  r.each.slice_after { |x| x.even? }.first(2)
end
def slice_mixed_before_block(r)
  r.each.slice_before { |x| x.odd? }.first(2)
end
p slice_mixed_after_block(1..4)
p slice_mixed_after_block(1..nil)
p slice_mixed_before_block(1..4)
p slice_mixed_before_block(1..nil)
p Range.new(1, 4).each.slice_after(2).to_a

def make_open_range
  1..nil
end
$slice_open_gv = (1..nil)
SLICE_OPEN_CR = (1..nil)
class SliceOpenHolder
  @@r = (1..nil)
  def initialize
    @r = (1..nil)
  end
  def ivar_slice
    @r.each.slice_after { |x| x.even? }.first(2)
  end
  def cvar_slice
    @@r.each.slice_after { |x| x.even? }.first(2)
  end
end
def slice_case_open(flag)
  r = case flag
      when 0 then 1..4
      else 1..nil
      end
  r.each.slice_after { |x| x.even? }.first(2)
end
def slice_case_bounded(flag)
  r = case flag
      when 0 then 1..4
      else 5..8
      end
  r.each.slice_after(2).to_a
end
def slice_via_method(r)
  r.each.slice_after { |x| x.even? }.first(2)
end
def slice_via_alias(r)
  r.each.slice_after { |x| x.even? }.first(2)
end
alias slice_via_alias_a slice_via_alias
def slice_via_send(r)
  r.each.slice_after { |x| x.even? }.first(2)
end

p make_open_range.each.slice_after { |x| x.even? }.first(2)
p $slice_open_gv.each.slice_after { |x| x.even? }.first(2)
p SLICE_OPEN_CR.each.slice_after { |x| x.even? }.first(2)
slice_holder = SliceOpenHolder.new
p slice_holder.ivar_slice
p slice_holder.cvar_slice
p slice_case_open(0)
p slice_case_open(1)
p slice_case_bounded(0)
m_slice = method(:slice_via_method)
p [slice_via_method(1..4), m_slice.call(1..nil)]
p [slice_via_alias(1..4), slice_via_alias_a(1..nil)]
p [slice_via_send(1..4), send(:slice_via_send, 1..nil)]

def slice_dia0(r); r.each.slice_after { |x| x.even? }.first(2); end
def slice_dia1(r); return slice_dia0(r) if ARGV.empty?; slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); slice_dia0(r); end
def slice_dia2(r); return slice_dia1(r) if ARGV.empty?; slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); slice_dia1(r); end
def slice_dia3(r); return slice_dia2(r) if ARGV.empty?; slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); slice_dia2(r); end
def slice_dia4(r); return slice_dia3(r) if ARGV.empty?; slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); slice_dia3(r); end
def slice_dia5(r); return slice_dia4(r) if ARGV.empty?; slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); slice_dia4(r); end
def slice_dia6(r); return slice_dia5(r) if ARGV.empty?; slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); slice_dia5(r); end
p [slice_dia6(1..4), slice_dia6(1..nil)]

class SliceSetterBlock
  attr_reader :res
  def initialize(val = nil)
    @val = val
    @res = nil
  end
  def foo
    @val
  end
  def foo=(r)
    @res = r.each.slice_after { |x| x.even? }.first(2)
    @val = r
  end
end
ssb1 = SliceSetterBlock.new
ssb1.foo = (1..4)
p ssb1.res
ssb2 = SliceSetterBlock.new
ssb2.foo ||= (1..nil)
p ssb2.res
ssb1.foo &&= (1..nil)
p ssb1.res
ssb3 = SliceSetterBlock.new
ssb3.foo, _ = (1..nil), 0
p ssb3.res
