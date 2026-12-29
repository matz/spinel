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
