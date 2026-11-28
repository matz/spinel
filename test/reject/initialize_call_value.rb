# initialize is compiled to return nothing, so the value of an explicit
# call of it, which CRuby answers with the method's last value, is not
# there: `p K.new.send(:initialize)` passed a void call and the C did not
# build. It is refused at this line (docs/limitations.md).
# spinel: reject-unsupported: unsupported value of a call of initialize
class K
  attr_reader :v
end
class K
  def initialize(a = 1) = @v = a
end
class K
  def initialize(a = 2) = @v = a * 10
end
p K.new.send(:initialize).inspect
