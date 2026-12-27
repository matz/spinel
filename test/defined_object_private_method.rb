# defined? of a bare call of Object's private method, before and after its def runs
p defined?(bump)
def bump = @n = 1
class K
  def go = bump
  def d = defined?(bump)
end
p defined?(bump), K.new.d
if ARGV.empty?
  class Object
    private def maybe = 1
  end
else
  class Object
    private def never = 1
  end
end
p defined?(maybe), defined?(never)
K.new.go
def self.x = defined?(bump)
p x
p [1].map { defined?(bump) }
p defined?(late)
class Object
  private
  def late = 1
end
p defined?(late)
class B < BasicObject
  def a = defined?(late)
end
p B.new.a
class K
  def self.c = defined?(late)
  p defined?(late)
  undef_method :late
  def a = defined?(late)
end
p K.c, K.new.a
