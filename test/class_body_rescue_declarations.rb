# The declarations of a rescued body which cannot raise there take effect
class P
  def x = 0
  private :x
rescue => e
  p e.message
end
p P.new.respond_to?(:x)

module Q
  class << self
    def x = 0
    undef x
  rescue ArgumentError
  end
end
p Q.respond_to?(:x)

class R
  class << self
    def x = 1
    alias z x
    raise "half"
  rescue RuntimeError => e
    p e.message
  end
end
p R.z

class S
  def x = 0
  alias z x
  raise "half"
rescue RuntimeError => e
  p e.message
end
p S.new.z

class T
  attr_accessor :v
  alias w v
  private
  def h = 1
  raise "half"
rescue RuntimeError
end
p T.new.w, T.new.respond_to?(:h)

# at the top level main has no protected, so the word raises and the def after it is not run
def q0 = 0
begin
  protected
  def t1 = 1
rescue NameError => e
  p e.class
end
p respond_to?(:t1, true)

begin
  protected :q0
  def t2 = 2
rescue NameError => e
  p e.class
end
p respond_to?(:t2, true)

begin
  private :q0
  def t3 = 3
rescue NameError => e
  p e.class
end
p t3

# undef handed a name twice raises at the second, so the def after it is not run
class Twice
  begin
    def x = 1
    attr_accessor :w
    undef x, :x
    def t1 = 1
  rescue NameError => e
    p e.class
  end
  begin
    undef w=, w=
    def t2 = 2
  rescue NameError => e
    p e.class
  end
end
p Twice.new.respond_to?(:t1), Twice.new.respond_to?(:t2)
