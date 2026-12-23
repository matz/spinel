# Exception.new with keywords: the message, except in the classes that take keywords of their own
def error
  yield
  p :none
rescue => e
  p e.class, e.message
end
p StandardError.new(k: 1).message, ArgumentError.new(k: 1, j: 2).message, StandardError.new(**{}).message
p KeyError.new("m", receiver: 1, key: 2).key, KeyError.new(receiver: 1, key: 2).message
p FrozenError.new("m", receiver: 5).receiver, NameError.new("m", :b, receiver: 6).receiver
p NoMethodError.new("m", :b, [1], receiver: 7).receiver
p NoMatchingPatternKeyError.new("m", matchee: { a: 1 }, key: :b).message
error { KeyError.new(k: 1) }
error { KeyError.new("m", key: 1, k: 1, "j": 2) }
error { NameError.new("a", :b, k: 1) }
error { FrozenError.new("a", key: 1) }
error { StandardError.new("a", k: 1) }
class Sub < KeyError; def initialize(m = "z", **kw) = super; end
p Sub.new("q", receiver: 3, key: 4).receiver
error { Sub.new(k: 1) }
p UncaughtThrowError.new(:t, :v, k: 1).class
error { SystemCallError.new(k: 1) }
error { SystemCallError.new("s" => 1) }
error { Errno::ENOENT.new(k: 1) }
error { KeyError.new("m", :n, k: 1) }
error { NoMatchingPatternKeyError.new("m", :n, k: 1) }
class Thrown < UncaughtThrowError; ruby2_keywords def initialize(*) = super; end
p Thrown.new("m", k: 1).class, Thrown.new("m", k: 1).value
error { Thrown.new(k: 1) }
