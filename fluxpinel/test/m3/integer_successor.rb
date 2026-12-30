max = 2**63 - 1
min = -2**63
[max, min, max + 1, min - 1, 0, -1].each do |n|
  p n.succ, n.next, n.pred
  p n.succ.pred == n, n.pred.next == n
end
p max.public_send(:succ), min.send(:pred)

class Integer
  def succ = :own
  def pred = :before
end
p max.succ, min.pred, max.next
