# A public_send of one of Kernel's private functions in a method every object
# has (a reopened Object) reaches the method_missing of a class that has one,
# and elsewhere raises naming the method private and self as it runs, beside
# a typed value too; a call on self with self written runs the function.
class E
  def method_missing(n, *a) = n == :format ? [:e_mm, n, a] : super
end
class F
  def method_missing(n, *a) = [:f_mm, n, a]
end
class C; end
class Object
  def ofmt = public_send(:format, "%d", 1)
  def ofmt2(x) = x ? [1, :a] : public_send(:format, "%d", 2)
  def oself = self.format("%d", 3)
  def oput = public_send(:putc, 65)
end

def show
  p yield
rescue NoMethodError => e
  p [e.class, e.message, e.name, e.receiver.class]
end

[E.new, F.new, C.new, 5, nil, "s", :y].each do |o|
  show { o.ofmt }
  show { o.oself }
  show { o.oput }
end
show { E.new.ofmt2(false) }
show { C.new.ofmt2(true) }
show { C.new.ofmt2(false) }
show { ofmt }
show { [E.new, C.new][ARGV.size].ofmt }
