# A method_missing that sends its name on with `*a, **k` hands a builtin's method no keywords where there are none, also
# beside a class method of the name that takes some.
require "time"
class D
  def self.iso8601(s, limit: 1) = [s, limit]
  def self.first(s, limit: 1) = [s, limit]
  def self.center(s, limit: 1) = [s, limit]
end
class Forward
  def initialize(t) = @t = t
  def method_missing(m, *a, **k, &b) = @t.__send__(m, *a, **k, &b)
  def respond_to_missing?(m, priv) = true
end
p Forward.new(Time.at(0).utc).iso8601(3), Forward.new(Time.at(0).utc).iso8601
p Forward.new([1, 2, 3]).first(2), Forward.new([1, 2, 3]).first
p Forward.new("ab").center(6, "*")
p Forward.new(D).iso8601("x", limit: 2), Forward.new(D).iso8601("y")
a = [3]
k = {}
p Time.at(0).utc.iso8601(*a, **k), D.iso8601(*a, **k)
k = {limit: 4}
p D.iso8601(*a, **k)
