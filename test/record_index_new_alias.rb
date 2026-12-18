Row = Struct.new(:value)
class << Row
  alias new []
  def [](value) = :override
end

k = Row
p k[1]
p k.new(2)
