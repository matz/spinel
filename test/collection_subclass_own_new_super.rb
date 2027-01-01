# A super in an Array or a Hash subclass's own `self.new` hands on the arguments, the keywords and the block.
class Haa < Hash
  def self.new(*a, &b)
    o = super
    o[:z] = 1
    o
  end
end
p Haa.new, Haa.new(3)[1], Haa.new { |h, k| k }[4]
class Hbb < Hash
  def self.new(*a, &b) = super
end
p Hbb.new(3)[1], Hbb.new
class Hcc < Hash
  def self.new(...) = super(...)
end
p Hcc.new(3)[1], Hcc.new { |h, k| k }[4], Hcc.new, Hcc.new(capacity: 4)
class Hdd < Array
  def self.new(...) = super(...)
end
class Kdd < Hdd; end
p Hdd.new(3), Hdd.new(2) { |k| k }, Hdd.new, Hdd.new(2, 1), Kdd.new(1), Kdd.new.class
class Hee < Hash
  def self.new(*a, &b) = super(*a, &b)
end
class Kee < Hee; end
p Hee.new(3)[1], Kee.new { |h, k| k }[4], Kee.new.class
class Aff < Array
  class << self
    def new(n, ...)
      super(n + 1, ...)
    end
  end
end
p Aff.new(1), Aff.new(1, 2), Aff.new(0) { |i| :z }
k = Aff
p k.new(1, 3), [Aff].map { |c| c.new(1, 4) }
