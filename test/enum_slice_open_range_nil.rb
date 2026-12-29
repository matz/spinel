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
].each do |label, fn|
  begin
    fn.call
    p [label, :ok]
  rescue NotImplementedError => ex
    p [label, ex.class]
  end
end
