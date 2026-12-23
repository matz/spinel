def fwd(t, m, *a, &b) = t.__send__(m, *a, &b)
p fwd([3, 1, 2], :min) { |a, b| b <=> a }
p fwd("x", :size)
p fwd([3, 1, 2], :max) { |a, b| b <=> a }
class Other
  def min(x) = x
  def max(x) = x
end
