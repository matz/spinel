class << Integer
  alias build sqrt
end

Row = Struct.new(:value)
class << Row
  alias build []
  def [](n) = :custom
end
def via(klass)
  klass.build(4)
end
p via(Integer), via(Row)
k = Row
p k.build(3).value
