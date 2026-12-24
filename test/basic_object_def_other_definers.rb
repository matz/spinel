# Which definition runs where BasicObject's is one of several: the nearer class's or Object's, and BasicObject's only
# from where it stands in the program.
p((5.early rescue "none yet"))
class BasicObject
  def early = "basic"
  def both = "basic"
  def closed = "basic"
  def twice = "first"
end
class Integer
  def both = "integer"
end
def main_def = "main"
class BasicObject
  def main_def = "basic"
end
p 5.early, 5.both, "a".both, main_def, 5.twice
class BasicObject
  def twice = "second"
end
p 5.twice, "a".twice

class BasicObject
  private :closed
end
p((5.closed rescue "closed"))

o = Object.new
def o.early = "singleton"
p o.early, Object.new.early
Rec = Struct.new(:early)
p Rec.new(8).early
