# Boxed Enumerators with zero-arg (y.yield) and multi-arg (y.yield(1, 2)) steps
# passed to item-yielding Enumerable methods (drop_while, find, partition,
# group_by, min_by, max_by, minmax_by) must preserve empty-step arity for block
# parameters while projecting returned/stored items (nil for empty step, fresh
# Array for multi-arg step).

source = Enumerator.new do |y|
  y.yield
  y.yield(nil)
  y.yield(1, 2)
end
boxed = [source, :other]

s1 = []
p [:dw_rest, boxed[0].drop_while { |*a| s1 << a; !a.empty? }, s1]
s2 = []
p [:dw_all, boxed[0].drop_while { |*a| s2 << a; true }, s2]
s3 = []
p [:dw_opt, boxed[0].drop_while { |a = :def| s3 << a; true }, s3]
s4 = []
p [:dw_one, boxed[0].drop_while { |x| s4 << x; true }, s4]
s5 = []
p [:dw_two, boxed[0].drop_while { |a, b| s5 << [a, b]; true }, s5]

s6 = []
p [:find_empty, boxed[0].find { |*a| s6 << a; a.empty? }, s6]
s7 = []
p [:find_multi, boxed[0].find { |*a| s7 << a; a.size == 1 && a[0].is_a?(Array) }, s7]
s8 = []
p [:part, boxed[0].partition { |*a| s8 << a; a.empty? }, s8]
s9 = []
p [:group_by, boxed[0].group_by { |*a| s9 << a; a.size }, s9]
s10 = []
p [:min_by, boxed[0].min_by { |*a| s10 << a; a.size }, s10]
s11 = []
p [:max_by, boxed[0].max_by { |*a| s11 << a; a.size == 1 && a[0].is_a?(Array) ? 2 : a.size }, s11]
s12 = []
p [:minmax_by, boxed[0].minmax_by { |*a| s12 << a; a.size == 1 && a[0].is_a?(Array) ? 2 : a.size }, s12]

# Boxed Hash and boxed each_with_index still yield each pair as one Array item
boxed_hash = [{ a: 1, b: 2 }, :other]
sh = []
p [:hash_dw, boxed_hash[0].drop_while { |*a| sh << a; false }, sh]
sh2 = []
p [:hash_dw2, boxed_hash[0].drop_while { |k, v| sh2 << [k, v]; k == :a }, sh2]

boxed_ewi = [[:x, :y].each_with_index, :other]
se = []
p [:ewi_dw, boxed_ewi[0].drop_while { |*a| se << a; false }, se]
se2 = []
p [:ewi_dw2, boxed_ewi[0].drop_while { |v, i| se2 << [v, i]; i == 0 }, se2]

# Typed Array receivers stay unboxed and unchanged
p [:int_dw, [1, 2, 3, 4].drop_while { |n| n < 3 }]
p [:int_part, [1, 2, 3, 4].partition(&:even?)]
p [:int_minby, [3, 1, 2].min_by { |n| n }]

# minmax_by initializes both bounds to the same projected object
mm = boxed_ewi[0].minmax_by { 0 }
p [:minmax_same_obj, mm, mm[0].equal?(mm[1])]

# Implied to_ary conversion still applies to a lone yielded element
class PairLike
  def to_ary
    [10, 20]
  end
end

pair_src = Enumerator.new do |y|
  y.yield
  y.yield(PairLike.new)
end
boxed_pair = [pair_src, :other]
sp1 = []
found_pair = boxed_pair[0].find { |a = :empty, b = 9| sp1 << [a, b]; a == 10 }
p [:pair_find, found_pair.class, sp1]
sp2 = []
p [:pair_tw, boxed_pair[0].take_while { |a = :empty, b = 9| sp2 << [a, b]; a == :empty }, sp2]

# Projected multi-value item passed to the block is the same object retained in results
mut_src = Enumerator.new { |y| y.yield(1, 2) }
boxed_mut = [mut_src, :other]
p [:mut_find, boxed_mut[0].find { |item| item << 3; true }]
p [:mut_minmax, boxed_mut[0].minmax_by { |item| item << 4; 0 }]
p [:mut_part, boxed_mut[0].partition { |item| item << 5; true }]
p [:mut_group, boxed_mut[0].group_by { |item| item << 6; :k }]
p [:mut_dw, boxed_mut[0].drop_while { |item| item << 7; false }]
p [:mut_minby_n, boxed_mut[0].min_by(1) { |item| item << 8; 0 }]
ewi_mut = [[:a].each_with_index, :other]
p [:mut_ewi_minmax, ewi_mut[0].minmax_by { |item| item << :x; 0 }]

# Forwarded real procs preserve empty-step zero-arg arity on boxed Enumerators
sfp1 = []
fp_find = proc { |*a| sfp1 << a; a.empty? }
p [:proc_find_empty, boxed[0].find(&fp_find), sfp1]
sfp2 = []
fp_dw = proc { |*a| sfp2 << a; true }
p [:proc_dw_all, boxed[0].drop_while(&fp_dw), sfp2]
sfp3 = []
fp_opt = proc { |a = :def| sfp3 << a; true }
p [:proc_dw_opt, boxed[0].drop_while(&fp_opt), sfp3]

# Block parameter default expressions must not inherit the outer empty-step marker
def invoke_one(&b)
  yield 7
end
sdef = []
def_cb = proc { |*a| sdef << a; 99 }
p [:default_expr_yield, boxed[0].drop_while { |x = invoke_one(&def_cb)| x == 99 }, sdef]
