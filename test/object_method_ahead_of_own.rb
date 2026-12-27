# A method of Object's runs for every object until its class defines its own:
# from outside, and from Object's own methods, whose self is any object. A
# builtin's reopening takes over the same way, and its super hands Object's
# method the builtin's value.
class Object
  def tag(a, b = side) = [a, b]
  def side = is_a?(StandardError) ? message : :obj
  def go = tag(1)
  def self_go = self.tag(2)
end
class A; end
class B < A; end
VALUES = [A.new, B.new, 5, 2.5, "str", :sym, nil, true, [1], { k: 1 }, "m".match(/m/),
          StandardError.new("bad"), ArgumentError.new("arg")]
def all = VALUES.map { |v| [v.tag(0), v.go, v.self_go] }
def direct = [5.tag(3), "lit".tag(3), :s.go, nil.go, 2.5.self_go, A.new.go, StandardError.new("new").tag(3), ArgumentError.new("e").go]
def show = (all + [direct]).each { |r| p r }
show
class A
  def tag(a, b = :a) = [:own_a, super(a, b)]
end
class Float
  def tag(a, b = :f) = [:own_float, self, super(a, b)]
end
class String
  def tag(a, b = :s) = [:own_string, self, super(a, b)]
end
show
class NilClass
  def tag(a, b = :n) = [:own_nil, super(a, b)]
end
class Symbol
  def tag(a, b = :y) = [:own_symbol, self, super(a, b)]
end
class MatchData
  def tag(a, b = :m) = [:own_match, self[0], super(a, b)]
end
class StandardError
  def tag(a, b = :e) = [:own_error, message, super(a, b)]
end
show
class B
  def tag(a, b = :b) = [:own_b, super]
end
show
