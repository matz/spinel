class K
  def initialize(v) = @v = v
  def to_s = "K#{@v}"
end
k = K.new(1)
p "%{a}" % {a: k}
