# a[start, len] and slice(start, len) on an Array held in a boxed slot: nil
# for a start past the end or before the beginning, [] for one at the end.
a = [1, 2]
a = nil if ARGV.size > 99
p a[3, 1]
p a[-3, 1]
p a.slice(5, 2)
p a[2, 1]
p a[-2, 5]
p a[0, 0]
p a[1, -1]
p a.slice(-1, 1)
s = ["x", "y"]
s = nil if ARGV.size > 99
p s[3, 1], s[2, 1]
