# A module's private or protected method that a begin defines and its rescue
# defines again keeps its visibility in a class that includes the module.
module Src
  def x(v) = "src:#{v}"
end
module Body
  begin
    Integer("1")
    def h(v) = "body:#{v}"
  rescue ArgumentError
    def h(v) = "clause:#{v}"
  end
  private :h
end
module Clause
  begin
    Integer("zz")
    define_method(:h, Src.instance_method(:x))
  rescue ArgumentError
    private def h(v) = "clause:#{v}"
  end
end
module Prot
  begin
    Integer("1")
    def h(v) = "prot:#{v}"
  rescue ArgumentError
    def h(v) = "clause:#{v}"
  end
  protected :h
end
module Pub
  begin
    Integer("1")
    def h(v) = "pub:#{v}"
  rescue ArgumentError
    def h(v) = "clause:#{v}"
  end
end
class A; include Body; def go = h(1); end
class A2 < A; end
class B; include Clause; def go = h(2); end
class C; include Prot; def go(o) = o.h(3); end
class D; include Pub; def go = h(4); end
class Closed
  def h(v) = "closed:#{v}"
  private :h
end
class E < Closed; include Pub; end
def try
  yield
rescue NoMethodError => e
  e.message[/\A(private|protected) method/]
end
p A.new.go, try { A.new.h(1) }, try { A2.new.h(1) }, A.new.send(:h, 5)
p B.new.go, try { B.new.h(2) }
p C.new.go(C.new), try { C.new.h(3) }, try { C.new.public_send(:h, 3) }
p D.new.go, try { D.new.h(4) }
p try { [A.new, D.new][0].h(6) }, try { [A.new, D.new][1].h(6) }
p A.new.respond_to?(:h), C.new.respond_to?(:h), D.new.respond_to?(:h)
p E.new.h(7), try { Closed.new.h(8) }
