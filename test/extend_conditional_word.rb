# A visibility word in an extended module applies only where it ran.
never = ARGV.size > 0
ran = ARGV.size == 0

module Skipped
  def a = 1
  private :a if ARGV.size > 0
end
module Ran
  def b = 2
  private :b if ARGV.size == 0
end
module Base
  def c = 10
end
module Sub
  include Base
  def c = super + 1
  private :c if ARGV.size > 0
end

class Host; end

def refused
  p yield
rescue NoMethodError => e
  puts e.message[/\A\w+ method '\w+'/]
end

o = Host.new
o.extend(Skipped)
refused { o.a }
p o.respond_to?(:a)
p o.public_send(:a)

q = Host.new
q.extend(Ran)
refused { q.b }
p q.respond_to?(:b)
p q.send(:b)

r = Host.new
r.extend(Sub)
refused { r.c }

s = Host.new
class << s
  include Skipped
end
refused { s.a }
p s.respond_to?(:a)

t = Host.new
t.extend(Skipped)
def t.x = 3
refused { t.a }
p t.x
