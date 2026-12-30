require "tsort"
class Other
  include TSort
  def tsort_each_node(&b) = [3, 4].each(&b)
  def tsort_each_child(n, &b) = (n == 3 ? [4] : []).each(&b)
end
p Other.new.tsort
