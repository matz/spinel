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

# A compiler guard must not dispatch equal? to the user's receiver.
class Switch
  def initialize(n)
    @n = n
    @receiver = self
  end
  def equal?(other)
    @receiver = Switch.new(2)
    false
  end
  def build(n) = @n
  def run = @receiver.build(4)
end
p Switch.new(1).run
