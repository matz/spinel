# slice_before(pattern) and slice_after(pattern) on a value that may hold
# another kind: the groups the pattern's === cuts.
b = [1, 3, 2, 3, 4]
b = nil if ARGV.size > 99
p b.slice_before(3).to_a
p b.slice_after(3).to_a
p b.slice_before { |x| x == 3 }.to_a
p b.slice_after(2..3).map(&:sum)
c = ["a", "b1", "c", "d1"]
c = 1 if ARGV.size > 99
p c.slice_before(/1/).to_a
p c.slice_after(/1/).to_a
h = {a: 1, b: 2}
h = [1] if ARGV.size > 99
p h.slice_before([:b, 2]).to_a
r = (1..6)
r = "s" if ARGV.size > 99
p r.slice_after(Integer).first(2)
