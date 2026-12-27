# an operator with a Float operand on a value whose class has none raises
# NoMethodError, and in the arm a class test does not take is not run
class T
  @h = { a: 1 }
  p(@h.is_a?(Float) ? @h * 1.0 : @h)
  def initialize
    @h = { a: 1 }
  end
  def go = @h = begin; @h; end; (@h.is_a?(Float) ? @h * 1.0 : @h)
end
p T.new.go
def h = { a: 1 }
p(h.is_a?(Float) ? h * 1.0 : h)
def t
  p yield
rescue NoMethodError => e
  puts e.message
end
t { h * 1.0 }
t { h - 1.0 }
t { h % 1.0 }
t { h ** 1.0 }
t { :a * 1.0 }
t { nil + 1.0 }
t { true / 1.0 }
t { "a" - 1.0 }
t { "a" / 1.0 }
t { (1..2) % 1.0 }
t { proc { } ** 1.0 }
t { "%.1f" % 1.0 }
