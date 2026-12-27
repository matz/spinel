# an object an alias of `new` builds, read out of an Array beside one of another class
class Other
  def value = :other
end
class Plain
  attr_reader :value
  def initialize(v) = @value = v
  class << self
    alias make new
    alias_method :mk2, :new
    def new(v) = make(v + 100)
    def twice(v) = [make(v), mk2(v * 2)]
  end
end
class Sub < Plain
  def value = super * 10
end
def pick(k)
  [Other.new, Plain.make(4), Plain.mk2(5), Plain.new(6), Sub.make(7), *Plain.twice(1), *Sub.twice(1)][k]
end
n = ARGV.size
9.times { |i| p pick(n + i).value }
Rec = Struct.new(:value)
class << Rec
  alias [] new
end
p [Other.new, Rec[3]][n + 1].value
only = [Plain.make(3), nil][n]
p only.value
