class Parts
  def pair(v = __callee__) = [v, __callee__]
  alias to_ary pair
end
p [0].concat(Parts.new, [3])
p Parts.new.pair
p Parts.new.to_ary(:explicit)
