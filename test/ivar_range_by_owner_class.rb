# An instance variable holds what the methods of its own object's classes write: a Range one class stores in it is
# found through a parent's or an extended module's method, whichever class shares that method, and not another class's.
class Base
  def self.fill(v) = @r = v
  def self.lazy = @m ||= (0..1)
  def self.get = @r
  def fill(v) = @r = v
end
class S1 < Base
  def self.via = [1, 2, 3, 4][@r]
  def self.mv = "abcd"[@r]
  def get = @r
end
class S2 < Base
  def self.via = [5, 6, 7, 8][@r]
  def get = @r
end
class S3 < S2
  def self.via = super
end
class Un < Base
  def self.via = @r
end
S1.fill(1..2); S2.fill(0); S3.fill(2..3)
p S1.via, S1.mv, S2.via, S3.via, S1.get, S2.get
S2.fill(1..1); p S2.via
module Ext
  def fillm(v) = @w = v
  def readm = [9, 8, 7][@w]
end
class E1; extend Ext; def self.own = @w; end
class E2; extend Ext; def self.own = "xyz"[@w]; end
class E3; include Ext; def own = [1, 2, 3][@w]; end
E1.fillm(0); E2.fillm(1..2); p E1.readm, E1.own, E2.readm, E2.own
e = E3.new; e.fillm(0..1); p e.readm, e.own
a = S1.new; a.fill(1..2); p a.get; b = S2.new; b.fill(3); p b.get
