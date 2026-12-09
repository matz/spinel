# send with a name known at run time finds a method made with alias or
# alias_method when another class defines the name with another number of
# parameters.
class Visitor
  def visit(object, collector = nil)
    name = :"visit_#{object.class.name}"
    if collector
      send name, object, collector
    else
      send name, object
    end
  end
end

class ToSql < Visitor
  private
    def visit_Integer(o, collector) = collector << "int #{o}"

    def unsupported(o, collector)
      collector << "unsupported #{o.class.name}"
    end

    alias :visit_String :unsupported
    alias :visit_Float :unsupported
    alias_method :visit_Symbol, :unsupported
    alias visit_NilClass visit_String
end

class Dot < Visitor
  private
    def visit_String(o) = "dot #{o}"
    def visit_Symbol(o) = "dot #{o.inspect}"
    def visit_NilClass(o) = "dot nil"
    alias visit_Integer visit_String
end

v = ToSql.new
p v.visit(1, +"")
p v.visit(1.5, +"")
p v.visit("s", +"")
p v.visit(:y, +"")
p v.visit(nil, +"")
d = Dot.new
p d.visit("d")
p d.visit(:e)
p d.visit(nil)
p d.visit(7)
begin
  v.visit("s")
rescue ArgumentError => e
  puts e.message
end
begin
  d.visit("d", +"")
rescue ArgumentError => e
  puts e.message
end

# An alias of a builtin's method, beside another class's method of that name
# with other counts: the alias is the builtin's.
class Saver
  alias saved_id object_id
  alias shown inspect
end
class Other
  def object_id(x) = x
  def inspect(a, b) = a + b
end
sv = Saver.new
p sv.send([:saved_id, :shown][ARGV.size]).is_a?(Integer)
p sv.send([:shown, :saved_id][ARGV.size]).is_a?(String)
p Other.new.object_id(3)
p Other.new.inspect(1, 2)

# Chains of aliases under the same names in several classes: each name is
# asked once.
class Ch0
  def c9(x) = x + 10
  alias c8 c9
  alias c7 c8
  alias c6 c7
  alias c5 c6
  alias c4 c5
  alias c3 c4
  alias c2 c3
  alias c1 c2
  alias c0 c1
end
class Ch1
  def c9(x) = x + 20
  alias c8 c9
  alias c7 c8
  alias c6 c7
  alias c5 c6
  alias c4 c5
  alias c3 c4
  alias c2 c3
  alias c1 c2
  alias c0 c1
end
class Ch2
  def c9(x) = x + 30
  alias c8 c9
  alias c7 c8
  alias c6 c7
  alias c5 c6
  alias c4 c5
  alias c3 c4
  alias c2 c3
  alias c1 c2
  alias c0 c1
end
cn = [:c0, :c9][ARGV.size]
p Ch0.new.send(cn, 1)
p Ch1.new.send(cn, 1)
p Ch2.new.send(cn, 1)
begin
  Ch1.new.send(cn)
rescue ArgumentError => e
  puts e.class
end
