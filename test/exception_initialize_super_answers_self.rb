# super in the initialize of a subclass of a builtin exception answers the
# exception itself, as Exception#initialize does.
class E1 < StandardError
  def initialize
    p super("boom")
  end
end
E1.new
class E2 < StandardError
  def initialize
    super("boom").tap { }
  end
end
puts E2.new.message
class E3 < RuntimeError
  def initialize(m)
    x = super
    p x.equal?(self), x.frozen?, x.message
  end
end
E3.new("hey")
class E4 < StandardError
  def initialize
    @y = super("z")
  end
  def y = @y
end
e = E4.new
p e.y.equal?(e)
class E5 < ArgumentError
  def initialize = super
end
p E5.new
class K < KeyError
  def initialize
    p super("m", receiver: {}, key: 1).key
  end
end
K.new
class X < SystemExit
  def initialize
    p super(3).status
  end
end
X.new
class Y < Errno::ENOENT
  def initialize
    p super("f").message
  end
end
Y.new
class N < NameError
  def initialize(*a)
    p super(*a).name
  end
end
N.new("q", :nm)
