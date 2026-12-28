# self in a method the program adds to Time, Range or String may be a subclass's instance: its class, what is_a? and a
# case say of it, its copies and the values self.class builds are the subclass's
class Time
  def kl = self.class
  def kl_name = self.class.name
  def twin = self.class.at(self)
  def made(d) = self.class.new(2000, 1, d)
  def zoned = self.class.new(2000, 1, 1, in: "+09:00")
  def made_each = [1, 2].map { |i| self.class.new(2000, 1, i) }
  def plain? = self.class == Time
  def asks = [is_a?(Stamp), kind_of?(Time), instance_of?(Time), Stamp === self]
  def arm
    case self
    when Stamp then :stamp
    else :time
    end
  end
  def copies = [dup, clone]
  def kind = self.class.kind
  def self.kind = :time
end
class Stamp < Time
  def self.kind = :stamp
end
class Late < Stamp
  def initialize(y, m, d) = super(y + 1, m, d)
end

def show(t)
  p t.kl, t.kl_name, t.twin.class, t.plain?, t.asks, t.arm, t.copies.map(&:class), t.kind
  p t.made(4).class, t.made(4).year, t.made(4).day, t.made_each.map(&:class), t.zoned.class, t.zoned.utc_offset
end
show(Stamp.at(3))
show(Time.at(3))
p Late.new(1, 1, 1).made(2).class, Late.new(1, 1, 1).made(2).year, Late.at(5).kl
[Stamp.at(1), Time.at(1)].each { |t| p t.kl, t.arm, t.made(3).class }

module Maker
  def make = self.class.new(2001, 2, 3)
  def own = self.class
end
class Time; include Maker; end
p Stamp.at(1).make.class, Time.at(1).make.class, Stamp.at(1).own, Time.at(1).make.month

class Range
  def kl = self.class
  def made = self.class.new(1, 2)
  def plain? = self.class == Range
end
class Span < Range; end
p Span.new(1, 3).kl, Span.new(1, 3).made.class, Span.new(1, 3).plain?, (1..2).kl, (1..2).made, (1..2).plain?

class String
  def asks = [is_a?(Word), instance_of?(String), (case self when Word then :word else :string end)]
  def copy = dup
end
class Word < String; end
p Word.new("a").asks, "a".asks, Word.new("a").copy.class, "a".copy.class, Word.new("ab").copy, "ab".copy + "c"
