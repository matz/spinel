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

# ...called bare, and an override that takes no such count only raises, whatever it answers
class Plain
  attr_reader :v, :f
  def initialize = (@v = 1; @f = 1.5)
  def none = v
  def own_none = self.v
  def one = v((puts "arg"; 5))
  def key = v(k: 3)
end
class One < Plain
  def v(x) = "one #{x}"
  def f(x) = x * 2.5
end
class Key < Plain
  def v(k: 0) = [:key, k]
end
[Plain.new, One.new, Key.new].each do |o|
  p try { o.none }, try { o.own_none }, try { o.one }, try { o.key }
  p try { o.v }, try { o.v(2) }, try { o.f }, try { o.f(2) }
end
p try { One.new.none }, try { One.new.f }, try { Key.new.key }

# An operand with a setup prelude (array literal) runs once, not once per refusal arm
$n = 0
class PreludeBase
  attr_reader :v
  def initialize = @v = 1
  def push_one = self.v([($n += 1)])
end
class PreludeSub < PreludeBase
  def v(x) = [:sub, x]
end
class PreludeKey < PreludeBase
  def v(k: 0) = [:key, k]
end
[PreludeBase.new, PreludeSub.new, PreludeKey.new].each do |o|
  $n = 0
  p [try { o.push_one }, $n]
end
