# `super` in a Time subclass's own class method makes an instance of it.
ENV["TZ"] = "UTC"
class T < Time
  def self.at(n, *) = super
  def self.utc(*) = super
  def self.local(y, m = 2) = super
  def self.mktime(y) = super(y, 3)
  def self.gm(...) = super
  def self.now = super()
end
p T.at(1.5).to_f, T.at(1, 2).usec, T.utc(2001, 2).month, T.local(2000).month, T.mktime(2000).month, T.gm(1999).year, T.now.class
class U < T
  def self.at(n) = super(n + 1)
end
p U.at(0).to_i, U.at(0).class, U.utc(2002).class, [1, 2].map { |i| U.at(i) }.map(&:to_i)
k = U
p k.at(3).to_i, k.at(3).class
class W < Time
  class << self
    def at(n)
      t = super
      t
    end
  end
end
p W.at(9).to_i, W.at(9).class, W.at(9) + 1 > W.at(9)
class V < Time
  def self.now(in: nil) = super
  def self.gm(y) = super
  def initialize(*) = (@x = 1)
  attr_reader :x
end
p V.now.class, V.gm(2003).year, V.gm(2003).x
