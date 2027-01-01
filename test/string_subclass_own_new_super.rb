# A super in a String subclass's own `self.new` hands on what it was given; an initialize takes it where there is one.
class Haa < String
  def self.new(...) = super(...)
end
p Haa.new("a"), Haa.new, Haa.new("a").class
class Hbb < Array
  def self.new(...) = super(...)
  def initialize(a, b = 1, &k)
    super(a) { |i| k ? k.call(i) : b }
  end
end
p Hbb.new(3), Hbb.new(2, 5), Hbb.new(2) { |i| i * 3 }
class Gbb < Hash
  def self.new(...)
    x = super
    x[:s] = 1
    x
  end
  def initialize(*a, k: 2, &b)
    super(*a, &b)
    self[:k] = k
  end
end
p Gbb.new, Gbb.new(4)[9], Gbb.new(k: 5), Gbb.new { |h, k| k }[8]
