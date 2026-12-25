# --ext-class fixture: the host can freeze any object it holds, so a method
# that stores an instance variable asks the frozen bit in a class the list
# names (In) and in one it leaves out (Out).
module ExtFreeze
  class In
    def initialize = @n = 1
    def bump = @n += 1
  end

  class Out
    def initialize = @n = 1
    def bump = @n += 1
  end

  #: (In) -> Integer
  def self.hit(i) = i.bump

  #: (Out) -> Integer
  def self.touch(o) = o.bump

  #: () -> Integer
  def self.both = hit(In.new) + touch(Out.new)
end
