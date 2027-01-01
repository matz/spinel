# A live walk must still respect a method defined on Enumerable.
module Enumerable
  alias length count
  def map
    :custom
  end
end

walk = [1, 2].each
p walk.map { break :unexpected }
p walk.map { |v| v }
p walk.inject(0) { |acc, x| acc + x }
p walk.inject { |acc, x| acc + x }
p walk.sum { |x| x }
p walk.sum(1) { |x| x }
