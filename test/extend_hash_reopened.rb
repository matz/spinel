# The program's own methods of Hash run on an extended one as on any other, called by name or by a builtin.
class Hash
  def inspect = "<#{respond_to?(:hi)}>"
  def to_s = "[#{respond_to?(:hi)}]"
  def wrap = self
  alias count_all size
end
module M
  def hi = size + 40
end
class Owner
  def initialize
    @h = { a: 1 }
    @h.extend M
  end
end
h = { a: 1 }
h.extend M
p h
p({ b: 1 })
puts "#{h}", h.to_s
p h.wrap.hi, h.count_all
p Owner.new.inspect.include?("<true>")
