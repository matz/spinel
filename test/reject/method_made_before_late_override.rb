# s.method(...) is made while Sub still inherits Base#reload; the override
# comes in a later reopening, so the Method runs Base#reload on a Sub and
# passes nil to Sub#initialize (CRuby raises TypeError from a + nil). Sub
# stays a self of Base#reload: refused where its Integer slot cannot hold the
# nil, raising as CRuby does under --int-overflow=promote.
class Base
  def initialize(a, b = nil)
    @v = "#{a}/#{b.inspect}"
  end
  attr_reader :v
  def reload(x); initialize(x, nil); nil; end
end
class Sub < Base
  def initialize(a = 0, b = 1)
    @v = "sub #{a + b}"
  end
end
s = Sub.new(1, 2)
m = s.method(ARGV[0] || "reload")
class Sub
  def reload(x); initialize(x, 2); nil; end
end
m.call(5)
p s.v
