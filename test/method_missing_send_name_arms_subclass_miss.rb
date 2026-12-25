# A send by a computed name on self (`send("#{name}=", v)`) in a class with
# no method_missing, inherited by one that has: the subclass's is handed the
# name, which no literal spells.
class Row
  attr_accessor :title, :depth
  def fill(name, v) = send("#{name}=", v)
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
d = Deep.new
Sub.new(d).fill("wid" + "th", 7)
p d.log
