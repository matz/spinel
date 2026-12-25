# `&.<=>` of a Time subclass on nil, after a `self` method of Time.
class Stamp < Time; end
class Time
  def me = self
end
def cmp(t) = t&.<=>(Time.at(4))
p cmp(Stamp.at(1).me)
p cmp(nil)
