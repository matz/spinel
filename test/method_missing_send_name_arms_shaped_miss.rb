# The same send on an object that has a method_missing hands it the name it
# computes, which no literal spells: `f.send("#{name}=", v)`.
class Row
  attr_accessor :title, :depth
  def fill(name, v) = send("#{name}=", v)
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk)
    @t.public_send(name, *args, &blk)
  end
  def respond_to_missing?(n, p = false) = true
  def assign(name, v) = send("#{name}=", v)
end
class Sub < Row
  def initialize(t) = @t = t
  def method_missing(name, *args) = @t.public_send(name, *args)
  def respond_to_missing?(n, p = false) = true
end
class Deep
  attr_reader :log
  def initialize = @log = []
  def width=(v)
    @log << v
  end
end
r = Row.new
f = Fwd.new(r)
%w[ti dep].zip(%w[tle th]) { |a, b| f.send("#{a}#{b}=", a) }
p r.title, r.depth
f.assign("tit" + "le", 5)
p r.title
d = Deep.new
Sub.new(d).fill("wid" + "th", 7)
p d.log
