class Hash
  alias_method :plain_set, :[]=
  def []=(k, v)
    plain_set(k, v * 10)
  end
end
class Sub < Hash
end
class Box
  def initialize = @h = {}
  def [](k) = @h[k]
  def []=(k, v)
    @h[k] = v + 1
  end
end
r = [Sub.new, Box.new][ARGV.size]
r[:k] ||= 1
r[:k] ||= 2
p r
b = [Box.new, Sub.new][ARGV.size]
b[:k] ||= 1
p b[:k]
