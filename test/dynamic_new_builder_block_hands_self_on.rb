# `self` in a class method written in a builder's block is the class the
# builder makes, not the module or class around it.
class Maker
  def initialize(k) = @k = k
  def make(v) = @k.new(v)
end
def give(k, v) = Maker.new(k).make(v).n
class Item
  def initialize(n) = @n = n
  def n = @n
end
module Outer
  Rec = Struct.new(:n) do
    def self.me = self
  end
  Dat = Data.define(:n) do
    def self.me = self
  end
end
class Around
  Rec = Struct.new(:n) do
    def self.me = self
  end
end
puts "Rec and Dat"
p({ Rec: 1, Dat: 2 })
p Outer::Rec.new(1).n + Outer::Dat.new(2).n + Around::Rec.new(3).n
p give(Outer::Rec.me, "rec")
p give(Outer::Dat.me, "dat")
p give(Around::Rec.me, "around")
