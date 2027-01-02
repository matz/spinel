# A private, protected or public that runs after objects of the class are made, or under a condition, hides or shows
# deconstruct and deconstruct_keys from then on.
def ary(x) = (x in [_, _])
def keys(x) = (x in {a: Integer})
def both(x) = [ary(x), keys(x)]

S = Struct.new(:a, :b)
s = S.new(1, 2)
p both(s)
class S
  private :deconstruct, :deconstruct_keys
end
p both(s)
class S
  public :deconstruct_keys
end
p both(s)

If = Struct.new(:a, :b)
class If
  if     private :deconstruct
  else
    private :deconstruct_keys
  end
end
p both(If.new(1, 2))
Cond = Struct.new(:a, :b) do
  private :deconstruct unless [1].size == 1
  private :deconstruct_keys if [1].size == 1
end
p both(Cond.new(1, 2))

L = Struct.new(:a, :b)
l = L.new(1, 2)
4.times do |i|
  p [i, both(l)]
  L.class_eval { private :deconstruct } if i == 1
  L.class_eval { public :deconstruct } if i == 2
  L.class_eval { protected :deconstruct_keys } if i == 0
end

# A class below: a word of its own stands ahead of a later one above, and one that repeats what it has does not.
P = Struct.new(:a, :b)
class Same < P
  public :deconstruct_keys
end
class Own < P
  def deconstruct = [7, 8]
end
class Hid < Own
  private :deconstruct
end
all = [P.new(1, 2), Same.new(1, 2), Own.new(1, 2), Hid.new(1, 2)]
p all.map { |x| both(x) }
class P
  private :deconstruct, :deconstruct_keys
end
p all.map { |x| both(x) }
class Hid
  public :deconstruct
end
p all.map { |x| both(x) }

# A class's own methods.
class C
  def initialize(a) = @a = a
  def deconstruct = [@a, 2]
  def deconstruct_keys(keys) = {a: @a}
end
class D < C
end
def f(x)
  case x
  in [a, 2] then a + 1
  in {a:} then a + 10
  else 0
  end
end
c = C.new(1)
d = D.new(5)
p f(c), f(d)
class D
  private :deconstruct
end
p f(c), f(d)
class C
  private :deconstruct_keys
end
p f(c), f(d)
class C
  private :deconstruct
end
p f(c), f(d)

# A method made private by its def, and shown later.
class Shown
  private def deconstruct = [1, 2]
  private
  def deconstruct_keys(keys) = {a: 1}
end
class Below < Shown
end
shown = [Shown.new, Below.new]
p shown.map { |x| both(x) }
class Shown
  public :deconstruct
end
p shown.map { |x| both(x) }
class Below
  public :deconstruct_keys
  protected :deconstruct
end
p shown.map { |x| both(x) }
