# spinel: share
# `clone(freeze: v)` takes true, false or nil itself. Any other object is
# refused by its class, and its `==` is not asked, whatever that one's
# visibility.

class Private
  private def ==(o) = (puts("asked"); true)
end
class Protected
  protected def ==(o) = (puts("asked"); true)
end
class Public
  def ==(o) = (puts("asked"); true)
end
class Same
  def ==(o) = o == true
end

Pair = Struct.new(:a)

def ask(o, v)
  c = o.clone(freeze: v)
  [c.frozen?, c.class]
rescue ArgumentError => e
  e.message
end

values = [true, false, nil, Private.new, Protected.new, Public.new, Same.new, 1, "true", :false]
["a".dup, "a".freeze, [1], { a: 1 }, Pair.new(1), Object.new, 1, :a, nil, 1..2].each do |o|
  puts o.class
  values.each { |v| p ask(o, v) }
end
