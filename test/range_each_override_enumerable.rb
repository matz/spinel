# Verify Enumerable calls on Range before reopen still use builtin Range#each,
# and after Range#each is reopened they dispatch through Range#each (matching CRuby 4.0).
p [:before_reopen, (1..3).map { |x| x + 1 }]

class Range
  def each
    yield 10
    yield 42
    :custom_ret
  end
end

def mapped(lo, hi)
  (lo..hi).map { |i| i + 1 }
end

def filtered(lo, hi)
  (lo..hi).select { |i| i > 20 }
end

def rejected(lo, hi)
  (lo..hi).reject { |i| i > 20 }
end

def includes_any(lo, hi)
  (lo..hi).any? { |i| i > 20 }
end

p mapped(1, 2), filtered(1, 2), rejected(1, 2), includes_any(1, 2)

rev = []
(1..3).reverse_each { |x| rev << x }
ewi = []
(1..3).each_with_index { |x, i| ewi << [x, i] }
sl = []
sl_ret = (1..3).each_slice(2) { |g| sl << g }
sl2 = []
sl_blk = proc { |g| sl2 << g }
sl2_ret = (1..3).each_slice(2, &sl_blk)
ee = []
ee_ret = (1..3).each_entry { |x| ee << x }

p [
  [:to_a, (1..3).to_a],
  [:entries, (1..3).entries],
  [:sort_by, (1..3).sort_by { |x| -x }],
  [:rev_blk, rev],
  [:rev_enum, (1..3).reverse_each.to_a],
  [:ewi_blk, ewi],
  [:ewi_blkless, (1..3).each_with_index.to_a],
  [:each_slice, sl, sl_ret.class == Range],
  [:each_slice_proc, sl2, sl2_ret.class == Range],
  [:each_entry, ee, ee_ret.class == Range],
  [:sum0, (1..3).sum],
  [:sum_int, (1..3).sum(10)],
  [:sum_flt, (1..3).sum(0.5)],
  [:sum_blk, (1..3).sum { |x| x * 2 }],
  [:count0, (1..3).count],
  [:count1, (1..3).count(42)],
  [:count_blk, (1..3).count { |x| x > 20 }],
  [:min0, (1..3).min],
  [:min1, (1..3).min(2)],
  [:min_blk, (1..3).min { |a, b| a <=> b }],
  [:max0, (1..3).max],
  [:max1, (1..3).max(2)],
  [:max_blk, (1..3).max { |a, b| a <=> b }],
  [:minmax0, (1..3).minmax],
  [:minmax_blk, (1..3).minmax { |a, b| a <=> b }],
  [:first0, (1..3).first],
  [:first1, (1..3).first(2)],
  [:size, (1..3).size],
  [:include?, (1..3).include?(2), (1..3).include?(42)],
]
