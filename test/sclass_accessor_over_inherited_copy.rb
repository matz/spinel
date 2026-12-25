# A subclass's own singleton accessor answers a call on self in its class
# methods ahead of the superclass's class method of the name, also where a
# send by a name the run gives makes the superclass's method copied to it.
R = Struct.new(:x)
class << R
  def tag(*a, **k, &b) = new(*a, **k, &b)
end
class C < R
  class << self
    attr_accessor :tag
    def build = tag
    def build_self = self.tag
  end
end
p C.send(:build)
p C.build_self
C.tag = :set
p C.build, C.send(:build_self)
p R.tag(1).send([:x, :itself][ARGV.size])
x = [1, 2]
p x.send([:size, :first][ARGV.size])
