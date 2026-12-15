# --emit-rbs writes a Struct.new or Data.define class's `new` with its
# members, and leaves out the iterators the class inherits from Struct.
Point = Struct.new(:x, :y)
pt = Point.new(1, 2)
p pt.x + pt.y
p pt.each_pair.to_a
Cfg = Struct.new(:name, keyword_init: true)
p Cfg.new(name: "a").name
Pair = Data.define(:l, :r)
p Pair.new(l: 1, r: 2).l
Own = Struct.new(:a) do
  def initialize(a) = super(a * 2)
end
p Own.new(3).a

Wide = Struct.new(:é, keyword_init: true)
