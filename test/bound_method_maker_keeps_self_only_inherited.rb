# Base#reload's `initialize(x, nil)` runs on a Base alone: Sub's reload is
# its own. A Method that `obj.method(name)` makes (aasm's
# `record.method(subject)`, whose arms name each method) runs obj's own
# lookup, so it does not make Sub a self of Base#reload, and the nil is not
# checked against Sub's Integer parameter. Only super_method or unbind would.
class Base
  def initialize(a, b = nil)
    @v = "#{a}/#{b.inspect}"
  end

  attr_reader :v

  def reload(x) = initialize(x, nil)
end

class Sub < Base
  def initialize(a = 0, b = 1)
    @v = "sub #{a + b}"
  end

  def reload(x) = initialize(x, 2)
end

b = Base.new(1)
s = Sub.new(1, 2)
b.reload(5)
s.reload(5)
p b.v, s.v
p b.method(ARGV[0] || "v").call
