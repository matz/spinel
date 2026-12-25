# `self.itself` hands Added to a constant: the hook may run for any class.
module Added
  X = self.itself

  def method_added(name) = puts("added #{name}")
end

class K
  extend Added::X
  class_eval "def one = 1"
end

p K.new.one
