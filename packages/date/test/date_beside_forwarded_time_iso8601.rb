require "date"
class Forward
  def initialize(t) = @t = t
  def method_missing(m, *a, **k, &b) = @t.__send__(m, *a, **k, &b)
  def respond_to_missing?(m, priv) = true
end
p Forward.new(Time.at(0).utc).iso8601(3)
