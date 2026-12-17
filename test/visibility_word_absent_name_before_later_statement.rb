# A visibility word in a class body that raises NameError at a name the
# class has none of, with more statements after it in the body: the names
# ahead of that one have changed, as when the word is the body's last
# statement.
def t
  yield
rescue NameError => e
  e.class
end
class Base
  def b = 2
  def c = 3
  def d = 4
  private def e = 5
  private def f = 6
end
p t { class Base; private :b, :nope; nil; end; :none }
p Base.new.respond_to?(:b)
p t { class Base; private :c, :nope2; p 1; end; :none }
p Base.new.respond_to?(:c)
p t { class Base; public :e, :nope3; nil; end; :none }
p Base.new.respond_to?(:e)
p t { class Base; private [:d, :nope4]; nil; end; :none }
p Base.new.respond_to?(:d)
p t { class Base; public "f", "nope5"; 0; end; :none }
p Base.new.respond_to?(:f)
p t { Base.new.b }
p Base.new.e
