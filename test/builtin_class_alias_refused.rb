# A call through a constant alias of a builtin class that the class itself
# would be refused for when compiling raises where it runs, so a program that
# does not reach it, or rescues it, still builds.
Rec = Struct
Val = Data
Kls = Class
Mod = Module
Span = Range
Cx = Complex
Tm = Time
Tab = Hash
List = Array

def unreached(flag, x, xs)
  if flag
    p Rec.new("Name"), Rec.new("Name", :b), Rec.new(x), Rec.new(:a, x), Rec.new(*xs), Rec.new([]), Rec.new(1)
    p Rec.new(x) { define_method(x) { 1 } }
    p Rec.new(x) { undef_method :to_a }
    p Val.define(x), Val.define(:a, *xs), Val.define(nil)
    made = Mod.new { x }
    p made
    p Span.new(1, 1r), Span.new(1, 2**70), Span.new(Tm.at(0), 1), Span.new(1, String), Span.new({}, nil)
    p Cx.rect(*xs), Cx.polar([]), Cx.rect({})
    puts "one" if Span.new(x)
    puts "tab" if Tab[true]
    puts "list" if List[]
    p Tm.at("a"), List.new(1, 2, 3), Span.new
  end
  "built"
end
puts unreached(false, 1, [1, 2])

base = [Object, 1][0]
if false
  Dyn = Kls.new(base) { def z = 1 }
  p Dyn
  Named = Rec.new("Named", :a)
  p Named.new(1)
end

def rescued = (yield; "no error") rescue "rescued"
puts rescued { Rec.new(1) }
puts rescued { Span.new(1, String) }
puts rescued { Span.new(Tm.at(0), 1) }
puts rescued { Cx.polar([]) }

# The forms that the class compiles still do.
Pt = Rec.new(:x, :y) do
  attr_reader :memo
  def sum = x + y
end
Kw = Rec.new(:a, keyword_init: true)
Pair = Val.define(:l, :r) { def flip = Pair.new(r, l) }
Sub = Kls.new(StandardError) { def message = "sub" }
Tools = Mod.new { def tool = 7 }
class UsesTools
  include Tools
end
p Pt.new(1, 2).sum, Kw.new(a: 1).a, Pair.new(l: 1, r: 2).flip.l, Sub.new.message, UsesTools.new.tool
p Span.new(1, 3).sum, Span.new("a", "c").to_a, Span.new(1, nil).first(2)
puts "true" if List[]
def counter = Rec.new(:n) { def twice = n * 2 }
p counter.new(4).twice

# So does Class.new of a class that no class can be made under here.
if false
  Wrapped = Kls.new(Integer) { def z = 1 }
  p Wrapped.new.z
  Lst = Kls.new(List)
  p Lst.new
end
