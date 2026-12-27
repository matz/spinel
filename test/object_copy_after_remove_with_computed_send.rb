# After a class removes its own dup, a call of it runs Object's copy and
# answers an instance of the class, also where the program has a send of a
# name only the run gives.
class RmCopy
  attr_reader :v
  def initialize(v); @v = v; end
  def dup = :own
  def mk = self.dup
  def self.rm = remove_method(:dup)
  def self.um = undef_method(:dup)
end

1.send(ARGV[0] || "itself")
ru = RmCopy.new(33)
RmCopy.rm
d = ru.dup
p [d.class, d.v]
d = ru.mk
p [d.class, d.v]
RmCopy.um
begin
  ru.dup
rescue NoMethodError => e
  p e.class
end
