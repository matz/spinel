# An instance variable written in a `class << self` body itself is the
# singleton class's own: the class's reader of the name reads nil.
class A
  class << self
    $u = (@v = 99)
    attr_reader :v
  end
end
p A.v
class B
  @w = 1
  class << self
    @w = 2
    attr_accessor :w
    def setw = (@w = 3)
    define_method(:getw) { @w }
  end
end
p B.w
p B.getw
B.setw
p B.w
