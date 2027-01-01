# A class that the program reopens or inherits from, written in C in CRuby:
# an instance variable of the program's own is its own, also under a name
# that the class uses for itself here.
require "date"

class Date
  attr_accessor :tag
  def peek = @jd
  def poke(v) = @jd = v
  def seen? = defined?(@jd)
end

class Holiday < Date
  attr_reader :label, :day2
  def setup(label)
    @label = label
    @day = "own"
    @year = [1, 2]
    self
  end
  def own = [@day, @year, @month]
end

class Stamp < DateTime
  attr_accessor :min2
  def mark(v)
    @hour = v
    self
  end
  def marked = @hour
end

d = Date.new(2020, 1, 2)
p d.instance_variables, d.peek, d.seen?
d.tag = 3
p d.tag, d.instance_variables
d.poke(7)
p d.peek, d.seen?, d.jd, d, d.instance_variables
d.poke("s")
p d.peek, d.instance_variable_get(:@jd), d.next_day.peek

h = Holiday.new(2021, 2, 3).setup("carnival")
p h.to_s, h.year, h.month, h.day, h.own, h.label, h.instance_variables, h.class
p h.dup.own, h.dup.day, (h + 1).day, (h + 1).own, (h + 1).class, h.saturday?, h.strftime("%Y-%m-%d")
n = ["@day", "@month"]
p h.instance_variable_get(n[0]), h.instance_variable_defined?(n[0]), h.instance_variable_defined?(n[1])
h.instance_variable_set(n[0], 9)
h.instance_variable_set(n[1], :m)
p h.day, h.month, h.own, h.instance_variables, h.instance_variable_get(n[1])
p h.remove_instance_variable(:@day), h.day, h.instance_variables
begin
  h.remove_instance_variable(:@jd)
rescue NameError => e
  p e.message
end

s = Stamp.new(2022, 3, 4, 5, 6, 7).mark(:x)
p s.to_s, s.hour, s.min, s.sec, s.marked, s.instance_variables, s.sec_fraction
s.min2 = 4
p s.instance_variables, s.min, s.min2, s.instance_variable_get(:@min2)
p [d, h, s].map { |x| x.instance_variables }

# equality, hash, Marshal, dup and freeze read the class's own fields
class Date
  def scribble = @jd = @day = @month = @year = @start = @day_fraction = :own
end
class DateTime
  def scribble_time = @hour = @min = @sec = @of = @sec_fraction = :own
end
c = Date.new(2020, 1, 2)
c.scribble
t = DateTime.new(2020, 1, 2, 3, 4, 5, "+02:00")
t.scribble
t.scribble_time
[[c, Date.new(2020, 1, 2)], [t, DateTime.new(2020, 1, 2, 3, 4, 5, "+02:00")]].each do |x, y|
  p x == y, x.eql?(y), x.hash == y.hash, x.dup == y, x.dup.instance_variables
  p Marshal.load(Marshal.dump(x)) == y, x + 1, x.start, x.freeze.yday
end
p t.hour, t.offset, t.sec_fraction
