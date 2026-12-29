# `X = Struct.new(:a)` and a `Q::X = 5` in another module: `class K < X`
# reads the Struct class, so its String class_eval runs.
class H
  def self.class_eval(s) = puts(s)
end
X = Struct.new(:a)
class K < X
  class_eval "def y = a"
end
module Q; X = 5; end
p K.new(1).y
