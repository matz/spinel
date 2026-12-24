class K
  attr_reader :v
  def initialize(v) = @v = v
  def ==(o) = o.is_a?(K) && @v == o.v
  def inspect = "I#{@v}"
end
p [[K.new(1), 5]].assoc(K.new(1))
p [[1, K.new(1)]].rassoc(K.new(1))
h = {a: K.new(1)}
p h == {a: K.new(1)}
