# X is a Struct, so the hook Struct got from Added runs for K, X's subclass.
module Added
  def method_added(name) = puts("added #{name}")
end

class Struct
  extend Added
end

X = Struct.new(:a)

class K < X
  class_eval "def one = 1"
end

p K.new(1).one
