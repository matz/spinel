# A bare super in a Data class's initialize(*rest, **kw), and one whose class nothing makes
Dw = Data.define(:amount, :unit) do
  def initialize(*rest, **kw)
    super
    $r = [:initialize, rest, kw]
  end
end
p Dw.new(1, "km"), $r
p Dw.new(amount: 2, unit: "m"), $r
class Mi < Data.define(:amount, :unit)
  def initialize(*, **)
    super
  end
end
p Mi.new(1, "km")
p Mi.new(amount: 2, unit: "m")
Me = Data.define(:amount, :unit)
Ms = Class.new(Me) do
  def initialize(amount:, unit:)
    super
  end
end
p Me.new(42, "km")
# the keywords are checked as Data's own are
begin
  Dw.new(amount: 1)
rescue ArgumentError => e
  p e.message
end
begin
  Dw.new(amount: 1, unit: 2, size: 3)
rescue ArgumentError => e
  p e.message
end
# a parent with its own initialize takes the rest as well
class Pa < Data.define(:a)
  def initialize(*rest, **kw)
    $seen = rest
    super(**kw)
  end
end
class Ch < Pa
  def initialize(*rest, **kw)
    rest << 9
    super
  end
end
p Ch.new(1), $seen
