# `f %= x`, with no other format in the program, converts an object of the
# program through its to_f or to_i.
class Real
  def to_f = 2.5
end
class Whole
  def to_i = 7
end
class Holder
  attr_reader :text
  def initialize(text) = @text = text
  def fill(x) = @text %= x
end

list = ["%.1f", 17]
f = list[0]
f %= Real.new
p f
plain = "%d and %s"
plain %= [Whole.new, :x]
p plain
holder = Holder.new("%03d")
holder.fill(Whole.new)
p holder.text
n = 17
n %= 5
p n
