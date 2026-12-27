# An instance of a class below Time is a Time, so a declared Time takes it, and
# it keeps its class there.
require "time"

class Time
  def self.mk = self.now
end

class Stamp < Time
  def hi = "hi"
end

#: () -> Time
def from_time = Time.mk.utc
#: () -> Time
def from_sub = Stamp.mk.utc
p from_time.class, from_sub.class

#: (untyped) -> Time
def from_value(k) = k.mk.utc
p from_value(Time).class, from_value(Stamp).class

#: () -> Time
def at0 = Stamp.at(0)
p at0.class, at0.to_i, at0.hi

#: (Time) -> Integer
def secs(t) = t.to_i
p secs(Stamp.at(5)), secs(Time.at(6))

#: (Time, Time) -> bool
def before(a, b) = a < b
p before(Stamp.at(1), Time.at(2)), before(Time.at(2), Stamp.at(1))

#: (bool) -> Time?
def maybe(x) = x ? Stamp.at(0) : nil
p maybe(true).class, maybe(false)

class Holder
  # @rbs @t: Time

  attr_accessor :u #: Time

  def initialize(t)
    @t = t
    @u = t
  end

  def c = @t.class
end
h = Holder.new(Stamp.at(5))
p h.c, h.u.class, Holder.new(Time.at(6)).c
h.u = Time.at(7)
p h.u.class, (h.u + 1).to_i

#: () -> Array[Time]
def both = [Stamp.at(0), Time.at(1)]
p both.map(&:class)

#: (String) -> Time
def parsed(s) = Time.iso8601(s).utc
p parsed("2020-01-02T03:04:05Z").class, parsed("2020-01-02T03:04:05Z").year
