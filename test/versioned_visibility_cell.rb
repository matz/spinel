# a method of two versions whose visibility word may not have run: each call asks the version's own visibility
def t; p yield; rescue NoMethodError => e; puts e.message; end
class A0
  def m = 1
  private :m if $0
  def m = 2 if ARGV.any?
end
t { A0.new.m }
p A0.new.respond_to?(:m), A0.private_instance_methods(false), A0.new.send(:m)
class B0
  def m = 1
  private :m if ARGV.any?
  def m = 2 if ARGV.any?
end
t { B0.new.m }
class C0
  def m = 1
  private :m if $0
  def m = 2 if $0
end
t { C0.new.m }
class D0
  def m = 1
  private :m if $0
  def m = 2
end
t { D0.new.m }

# receivers, sends, method objects and a subclass that opens it
class A1
  def m(x, k: 1) = x + k
  private :m if $0
  def m(x, k: 1) = 2 if ARGV.any?
  def own = m(1)
  def own2 = self.m(2, k: 3)
  def other(o) = o.m(1)
end
class B1 < A1
  def sub = m(5)
end
a = A1.new
t { a.m(1) }
t { a.own }
t { a.own2 }
t { a.other(A1.new) }
t { B1.new.sub }
t { a&.m(1) }
t { a.public_send(:m, 1) }
t { a.send(:m, 1) }
t { a.method(:m).call(4) }
t { [a, "s"].first.m(1) }
t { [a].map { |x| x.m(1) } }
t { [1].map(&a.method(:m)) }
p a.respond_to?(:m), a.respond_to?(:m, true), A1.public_method_defined?(:m), A1.private_method_defined?(:m)
class B1
  public :m
end
t { B1.new.m(1) }
t { a.m(1) }

# protected
class A2
  def m = 1
  protected :m if $0
  def m = 2 if ARGV.any?
  def other(o) = o.m
end
t { A2.new.m }
t { A2.new.other(A2.new) }
class A3
  def m = 1
  if $0
    protected :m
  else
    private :m
  end
  def m = 2 if ARGV.any?
  def other(o) = o.m
end
class X3
  protected def m = 0
end
class P3
  def m = 1
  private :m if $0
  def m = 2 if ARGV.any?
  def other(o) = o.m
end
t { A3.new.m }
t { A3.new.other(A3.new) }
t { P3.new.m }
t { P3.new.other(P3.new) }
class Q3
  def k = 1
  protected :k
  def k = 2 if ARGV.any?
  private def z = 1
  def z = 2 if ARGV.any?
  def other(o) = [o.k, (o.z rescue $!.message)]
end
t { Q3.new.k }
t { Q3.new.other(Q3.new) }

# method_missing, a module's method and a section in a branch
class A4
  def m = 1
  private :m if $0
  def m = 2 if ARGV.any?
  def method_missing(n, *a) = "mm #{n}"
  def respond_to_missing?(*) = true
end
t { A4.new.m }
class C4
  def m = 1
  private :m if ARGV.any?
  def m = 2 if ARGV.any?
  def method_missing(n, *a) = "mm #{n}"
end
t { C4.new.m }
module M
  def m = 1
  private :m if $0
  def m = 2 if ARGV.any?
end
class D4; include M; end
t { D4.new.m }
class E4
  if $0
    def m = 1
    private
    def k = 3
  else
    def m = 2
    def k = 4
  end
end
t { E4.new.m }
t { E4.new.k }
