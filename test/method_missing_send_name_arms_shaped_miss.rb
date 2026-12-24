# The same send on an object that has a method_missing hands it the name it
# computes, which no literal spells: `f.send("#{name}=", v)`.
class Row
  attr_accessor :title, :depth
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args)
    @t.public_send(name, *args)
  end
  def respond_to_missing?(n, p = false) = true
  def assign(name, v) = send("#{name}=", v)
end
r = Row.new
f = Fwd.new(r)
%w[ti dep].zip(%w[tle th]) { |a, b| f.send("#{a}#{b}=", a) }
p r.title, r.depth
f.assign("tit" + "le", 5)
p r.title
