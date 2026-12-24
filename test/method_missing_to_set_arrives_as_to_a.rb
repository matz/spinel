class W
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = (puts "mm #{m}"; @o.__send__(m, *a, &b))
  def respond_to_missing?(*) = true
end
w = W.new([3,1,2])
p w.to_set.size
