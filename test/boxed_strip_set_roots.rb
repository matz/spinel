# spinel: gc-stress
# The first set's to_str can replace the slot holding the second set.
# All three methods must use the arguments captured before conversion.
class StripChars
  def initialize(chars) = @chars = chars
  def to_str = @chars
end

class StripSets
  def initialize
    @later = StripChars.new("x")
  end

  def to_str
    @later = StripChars.new("y")
    GC.start
    "xy"
  end

  def trim(s)
    p s.strip(self, @later)
  end

  def left(s)
    p s.lstrip(self, @later)
  end

  def right(s)
    p s.rstrip(self, @later)
  end
end

s = ["xyx", 1][ARGV.size]
StripSets.new.trim(s)
StripSets.new.left(s)
StripSets.new.right(s)
