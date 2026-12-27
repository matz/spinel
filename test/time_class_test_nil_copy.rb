# A Time local that may be nil answers class tests as nil does when it is
# read through a copy or as the value of parentheses.
def time(set)
  x = Time.at(0) if set
  y = x
  z = (1; y)
  [("a".dup; x).is_a?(Time), y.instance_of?(Time), Time === z, z.kind_of?(Comparable), (Object.new; x).nil?, y.nil?]
end
p time(false), time(true)
