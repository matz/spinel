# slice_before and slice_after with a pattern on an Enumerator a local
# holds, or on the windows of a walk that ends, and the block forms of the
# run groupings over the [element, index] pairs, read the walk to its end
# as CRuby's do; the pattern runs ahead of the walk
def pat(x) = x
e = [1, 2, 3, 4].each
p e.slice_before(3).to_a
p e.slice_after(2).to_a
p e.slice_before(pat(3)).to_a
p e.slice_after(pat(2..3)).to_a
p (1..4).each_slice(2).slice_after(pat([1, 2])).to_a
log = []
g = [1, 2, 3].each
p g.slice_before((log << :pat; 2)).to_a, log
p({a: 1, b: 2}.each.slice_before([:b, 2]).to_a)
p [[1, 2], [3, 4]].each_with_index.slice_after { |(a, i)| i.even? }.to_a
p [1, 2, 3].each_with_index.slice_before { |x, i| i == 1 }.to_a
p [1, 2, 4].each_with_index.slice_when { |a, b| b[0] - a[0] > 1 }.to_a
p [1, 1, 2].each_with_index.chunk_while { |a, b| a[0] == b[0] }.to_a
