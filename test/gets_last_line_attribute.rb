# A gets of an attribute, on a value that may be a StringIO: the attribute's
# leaves $_ alone, beside a class with a def of the name and without one.
require 'stringio'
class Feed
  def gets = "feed"
end
class Reader
  attr_reader :gets
  def initialize(v) = @gets = v
end
def m(io)
  $_ = "before"
  v = io.gets
  p [v, $_]
end
m(StringIO.new("a\n"))
m(Feed.new)
m(Reader.new("acc"))

class Lone
  attr_reader :readline
  def initialize(v) = @readline = v
end
def l(io)
  $_ = "before"
  v = io.readline
  p [v, $_]
end
l(StringIO.new("b\n"))
l(Lone.new("attr"))
