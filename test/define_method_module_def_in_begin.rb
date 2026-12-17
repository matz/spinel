# define_method with a module's instance_method whose def sits in a
# begin block of the module body.
module Esc
  begin
    def h(s) = s + "!"
  ensure
    nil
  end
  begin
    nil
  ensure
    def g(s) = s + "?"
  end
  begin
    def k(s) = s * 2
  rescue
    nil
  end
  begin
    begin
      def j(s) = "<#{s}>"
    ensure
      nil
    end
  end
end
class Page
  define_method(:e, Esc.instance_method(:h))
  define_method(:f, Esc.instance_method(:g))
  define_method(:m, Esc.instance_method(:k))
  define_method(:n, Esc.instance_method(:j))
end
pg = Page.new
p pg.e("b"), pg.f("c"), pg.m("d"), pg.n("e")
p Page.instance_methods(false).sort
