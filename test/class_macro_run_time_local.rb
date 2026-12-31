# A class macro that keeps a value only the run time knows in a local
# (`x = rand(1)`, `x = ENV["..."]`) still defines what it names, and the
# statements that read the local see that value.
class Own
  def self.attr_reader(n)
    x = rand(1)
    (@l ||= []) << [n, x]
    @last = x
    super(n)
  end
  def self.l = [@l, @last]
  attr_reader :a
  attr_reader :b
  def initialize = @a = @b = 1
end
p Own.l, Own.new.a, Own.new.b

class Field
  def self.field(n)
    x = ENV["SPINEL_TEST_NO_SUCH_VARIABLE"]
    @m = [n, x]
    attr_accessor n
    x = 5
    @x = x
  end
  def self.m = [@m, @x]
  field :a
end
f = Field.new
f.a = 3
p Field.m, f.a

