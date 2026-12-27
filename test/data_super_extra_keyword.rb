# a bare super in a Data's initialize passes a keyword parameter which names no member, and Data raises for it
def t
  p yield
rescue ArgumentError => e
  puts e.message
end
D = Data.define(:q) do
  def initialize(q:, z: 2)
    super
  end
end
t { D.new(q: 1) }
t { D.new(1) }
E = Data.define(:q, :r) do
  def initialize(q:, r: 0, y: nil, z: 2)
    super
  end
end
t { E.new(q: 1) }
F = Data.define(:q) do
  def initialize(q:, z: 2)
    super(q: q + z)
  end
end
t { F.new(q: 1) }
G = Data.define(:q) do
  def initialize(q: 5)
    super
  end
end
t { G.new }
