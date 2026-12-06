# A call on a value of more than one type, a call's answer or an Array
# element, reaches the method_missing of the object it holds when that
# hook forwards with a rest splat (the delegator shape).

class W
  def method_missing(m, *a, &b) = [1, 2, 3].__send__(m, *a, &b)
end

def id(v) = v
id("x") if ARGV.size > 99

p(id(W.new).map { |x| x * 2 })
p(id(W.new).each { |x| p x })
p id(W.new).size
p id(W.new).first
p id(W.new).push(4)
p id(W.new).join("-")
p id(W.new).include?(1)
begin
  id(W.new).frob
rescue NoMethodError => e
  p e.message
end
p(id(W.new).select { |x| x > 1 })
p(id(W.new).reject { |x| x > 1 })
p(id(W.new).sum { |x| x })
p(id(W.new).each_with_index { |x, i| p i })
p id(W.new).map(&:to_s)
p(id(W.new).find { |x| x > 1 })
p(id(W.new).count { |x| x > 1 })
p(id(W.new).inject { |s, x| s + x })
p id("abc").size

class V
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
end

def mapped(w) = [w, "x"][0].map { |x| x * 2 }
p mapped(V.new([1, 2, 3]))
def sized(w) = [w, "x"][0].size
p sized(V.new({a: 1}))
p sized(V.new(1..4))

class Wrapper
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = b ? @o.__send__(m, *a, &b) : @o.__send__(m, *a)
end
p id(Wrapper.new("abc")).upcase

class S
  def method_missing(m, *a) = [3, 1, 2].public_send(m, *a)
end
p id(S.new).sort
p id(S.new).max
