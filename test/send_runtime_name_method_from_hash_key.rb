# A key written in a Hash may be the name of a send: `method` is reached through one.
class Box
  def add(n) = n + 1
  def add2(n) = n + 2
end
b = Box.new
{ add: 1, method: :add2 }.each do |name, arg|
  r = b.send(name, arg)
  p r.is_a?(Method) ? r.call(5) : r
end
