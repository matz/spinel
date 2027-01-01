# spinel: rbs-seed-run
# A Struct's super whose arguments are spread, into members the signature pins to a number.
PinnedOne = Struct.new(:x) do
  def initialize
    super(1, 2)
  end
end
begin
  p PinnedOne.new
rescue ArgumentError => e
  puts e.message
end
PinnedTwo = Struct.new(:x, :y) do
  def initialize(*a, **k) = super
end
p PinnedTwo.new(1, 2.5), PinnedTwo.new(x: 3, y: 4.5)
begin
  PinnedTwo.new(1, 2.0, 3)
rescue ArgumentError => e
  puts e.message
end
