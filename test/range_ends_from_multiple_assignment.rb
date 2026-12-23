# Under --int-overflow=promote a Range of two boxed ends is built as an
# Integer Range unless an end is known to be no number. An end written by
# a tuple assignment (`a, b = x, y`) was not read: Range.new(b, a) of two
# Arrays was 0..0, and of two Strings raised "bad value for range".
a, b = [[1, 2, 3], 1].first, [[9], 1].first
p Range.new(b, a)
s, e = ["a", 1].first, ["c", 1].first
p Range.new(s, e).to_a
x, y = 1, 5
p Range.new(x, y).sum
f, g = [1.5, 1].first, 4
p Range.new(f, g).include?(2.5)
q, r = [[1, :a].first, 1].first, [3, 1].first
p (q..r).to_a
