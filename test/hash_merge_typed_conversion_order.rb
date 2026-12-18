class Source
  def initialize(dst)
    @dst = dst
    @dst[3] = 9
  end
  def to_hash
    @dst[2] = 3
    {1 => 4}
  end
end
h = {1 => 2}
p h.merge(Source.new(h))
p h
h = {1 => 2}
p h.merge(Source.new(h)) { |_, old, value| old + value }
p h
