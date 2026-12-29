# A reader called with an argument is the reader's to refuse: a subclass's own def of the name may take it
class Base
  attr_reader :v
  def initialize = @v = 1
  def keyword = self.v(k: 1)
  def positional = self.v(5)
end
class Keyword < Base
  def v(k: 0) = [:sub, k]
end
class Positional < Base
  def v(x) = [:pos, x]
end
def try = (yield rescue [$!.class, $!.message])
p try { Base.new.keyword }, try { Keyword.new.keyword }
p try { Base.new.positional }, try { Positional.new.positional }, try { Keyword.new.positional }

# ...a String's, whose slot is shared with an append, and in a statement
class Named
  attr_reader :s
  def initialize = (@s = "x".dup; @s << "y")
  def keyword = (self.s(k: 1) << "z")
  def statement
    self.s(k: 4)
    :done
  end
end
class Renamed < Named
  def s(k: 0) = "sub#{k}".dup
end
[Named.new, Renamed.new].each { |x| p try { x.keyword }, try { x.statement } }
