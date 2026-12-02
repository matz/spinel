# A public method of the roots every object has, in a module Object includes
# or a reopened class Object, answers a Kernel function's name ahead of Kernel's
# private function, so a public_send or an explicit receiver reaches it rather
# than the receiver's method_missing. A top-level def and a private reopening
# are private, so the call stays closed and method_missing answers it, until a
# `public` word in class Object opens the top-level def.
module Inc
  def format(*a) = [:inc_format, a]
end
class Object
  include Inc
  def sprintf(*a) = [:obj_sprintf, a]
end
class E
  def method_missing(n, *a) = [:e_mm, n]
end
class F; end

def putc(*a) = [:top_putc, a]

def show
  p yield
rescue NoMethodError => e
  p [e.class, e.name, e.receiver.class]
end

p E.new.public_send(:format, "%d", 3)
p E.new.format("%d", 3)
p E.new.public_send(:sprintf, "x")

[E.new, F.new, nil, 5].each do |o|
  show { o.public_send(:format, "%d", 1) }
  show { o.send(:format, "%d", 2) }
  show { o.format("%d", 3) }
  show { o.public_send(:sprintf, "y") }
  show { o.sprintf("z") }
  show { o.public_send(:putc, 65) }
end

b = [E.new, 5, nil][ARGV.size]
show { b.public_send(:format, "%d", 4) }
show { b.format("%d", 5) }
show { b.public_send(:sprintf, "w") }
show { b.public_send(:putc, 66) }

class Object
  private def format(*a) = [:obj_private_format, a]
end
show { E.new.public_send(:format, "%d", 6) }
show { E.new.send(:format, "%d", 7) }
show { F.new.public_send(:format, "%d", 8) }
show { b.public_send(:format, "%d", 9) }

class Object
  public :putc
end
p E.new.public_send(:putc, 67)
p F.new.putc(68)
