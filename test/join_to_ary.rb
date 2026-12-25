class K
  def to_ary = ["x", "y"]
end
k = K.new
puts [k].join("-")
puts [k, 1].join("-")
puts ([k] * "+")
