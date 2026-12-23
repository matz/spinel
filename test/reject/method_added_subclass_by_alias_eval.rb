# K is P's subclass through Q, so P's method_added runs for the def the
# String makes: the String is not compiled ahead of the hook.
module Added
  def method_added(name) = puts("added #{name}")
end

class P
  extend Added
end

Q ||= P

class K < Q
  class_eval "def one = 1"
end

p K.new.one
