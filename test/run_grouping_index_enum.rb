# chunk_while, slice_when, chunk, slice_before and slice_after chained on each_index or each_with_index, consumed at once.
def t(n)
  p [n, yield]
rescue StandardError, NotImplementedError => e
  p [n, e.class]
end
a = [1, 2, 4, 5]
x = [a, 1][0]
h = [{ a: 1, b: 1, c: 2 }, 1][0]
t(:ei) { a.each_index.chunk_while { |i, j| a[j] == a[i] + 1 }.to_a }
t(:map) { a.each_index.chunk_while { |i, j| a[j] == a[i] + 1 }.map { |r| r.sum } }
t(:each) { r = []; a.each_index.slice_when { |i, j| j.odd? }.each { |g| r << g }; r }
t(:first) { x.each_index.chunk_while { |i, j| j.odd? }.first }
t(:first2) { x.each_index.slice_when { |i, j| j.odd? }.first(1) }
t(:lazy) { x.each_index.slice_when { |i, j| j.odd? }.lazy.map(&:size).first(2) }
t(:next) { e = x.each_index.chunk_while { |i, j| j.odd? }; [e.next, e.next] }
t(:chunk) { x.each_index.chunk { |i| x[i] > 2 }.map { |k, v| [k, v.size] } }
t(:chunk_h) { x.each_index.chunk { |i| x[i] > 2 }.to_h }
t(:hash) { h.each_with_index.chunk_while { |(p1, _), (p2, _)| p1[1] == p2[1] }.to_a }
t(:wi) { x.each_with_index.slice_when { |(v, _), (w, _)| w > v + 1 }.map { |g| g.map(&:first) } }
t(:wi1) { x.each.with_index(1).chunk_while { |i, j| j[0] == i[0] + 1 }.to_a }
t(:empty) { [].each_index.chunk_while { |i, j| true }.to_a }
t(:size) { x.each_index.chunk_while { |i, j| true }.count }
t(:brk) { x.each_index.chunk_while { |i, j| break :out if j == 2; true }.to_a }
t(:sb) { x.each_index.slice_before { |i| i == 2 }.to_a }
t(:sa) { x.each_index.slice_after { |i| i == 2 }.map(&:last) }

def runs(buffer)
  buffer.each_index.chunk_while { |a, b| buffer[a].empty? == buffer[b].empty? }.map { |l| [l.first, l.last] }
end
p runs(["a", "b", "", "c"])
p runs([[1], [], []])
