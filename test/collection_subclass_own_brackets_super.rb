# A super in an Array or a Hash subclass's own `self.[]` builds the receiving class from the arguments it is given.
class Baa < Array
  def self.[](...) = super(...)
end
p Baa[1, 2], Baa[3], Baa[]
class Bbb < Array
  def self.[](*a) = super(*a)
  def self.new(*a, &b) = super(*a, &b)
end
p Bbb[1, 2], Bbb[3], Bbb.new(2, 0), Bbb.new(1) { |i| i }
class Bcc < Array
  def self.[](a, b)
    super(b, a)
  end
end
p Bcc[2, 3], Bcc[1, 2].class
class Hdd < Hash
  def self.[](*a)
    super
  end
end
p Hdd[a: 1], Hdd[[[1, 2]]], Hdd[1, 2].class
class Bee < Array
  def concat(*) = raise("own concat")
  def initialize(a) = raise("own init")
  def self.[](*a) = super(*a, 9)
  def tag = :t
end
class Cee < Bee; def self.[](*) = super; end
p Bee[1, 2], Cee["a", :b], Cee[1].class, Cee[2].tag, Bee[1].class
class Hff < Hash
  def update(*) = raise("own update")
  def []=(k, v)
    raise "own store"
  end
  def self.[](*a)
    h = super
    h.default = 5
    h
  end
end
class Iff < Hff; end
p Hff[a: 1], Hff[[[1, 2]]][7], Iff["a", 2].class, Hff[{b: 1}].class
p((Hff[1] rescue $!.class))
class Hgg < Hash
  def self.[](...) = super(...)
end
class Ggg < Hash
  def self.[](h) = super(h.transform_keys(&:to_s))
end
p Hgg[a: 1], Hgg[[[1, 2]]], Hgg[1, 2], Hgg[], Ggg[{a: 1}], Ggg[a: 2].class
class Bhh < Array
  class << self
    def [](*items) = super(*items.map { |i| i * 2 })
  end
end
p Bhh[1, 2], Bhh[1, 2].class, Bhh["a"], Bhh[].class
class Aii < Array
  def self.[](*a) = [:top, *a]
end
class Bii < Aii
  def self.[](*a) = super
end
p Bii[1], Aii[2]
module Mii; def [](*a) = [:m, a]; end
class Dii < Array
  extend Mii
  def self.[](*a) = super
end
p Dii[1]
class Sjj < Array
  def self.[](a, b = 3, *r) = super
  def self.of(*a) = self[*a]
end
x = Sjj[1]
x << 4
p x, Sjj.of(1, 2, 3, 4), Sjj.of(1).class, Sjj[*[5, 6]]
