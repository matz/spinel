# `t.count(*a, &b)` (index, find_index) on a receiver of more than one
# class, b the method's own block that no call hands: the block's arm is
# never taken, and the value's and the bare call's answer.
def cnt(t, *a, &b) = t.count(*a, &b)
def idx(t, *a, &b) = t.index(*a, &b)
def fidx(t, *a, &b) = t.find_index(*a, &b)
def pick(n) = n == 0 ? [3, 1, 2, 2] : [1, "l", "l"]
2.times do |i|
  x = pick(i)
  p cnt(x, i == 0 ? 2 : "l")
  p cnt(x)
  p idx(x, i == 0 ? 2 : "l")
  p fidx(x, i == 0 ? 2 : "l")
end
def cnt2(t, *a, &b) = t.count(*a, &b)
def strs(n) = n == 0 ? [3, 1, 2] : "hello"
2.times do |i|
  x = strs(i)
  p cnt2(x, i == 0 ? 2 : "l")
end
p cnt2(strs(0)) { |v| v > 1 }
