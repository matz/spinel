# A pattern asks its subject respond_to?(:deconstruct) or respond_to?(:deconstruct_keys) first: one that hides the
# method, by private, protected or undef, does not match, whatever class gives it.
S = Struct.new(:a, :b) do
  private :deconstruct
  private :deconstruct_keys
end
class T < Struct.new(:a, :b)
  protected :deconstruct, :deconstruct_keys
end
U = Struct.new(:a, :b, keyword_init: true) do
  undef deconstruct
  undef deconstruct_keys
end
V = Struct.new(:a, :b) { private :deconstruct }
W = Struct.new(:a, :b) do
  private def deconstruct = [1, 2]
  private
  def deconstruct_keys(keys) = {a: 1}
end
X = Struct.new(:a, :b) do
  private :deconstruct, :deconstruct_keys
  public :deconstruct, :deconstruct_keys
end
D = Data.define(:a, :b) { private :deconstruct_keys }
class C
  def initialize(a, b)
    @a = a
    @b = b
  end
  def deconstruct = [@a, @b]
  def deconstruct_keys(keys) = {a: @a, b: @b}
  private :deconstruct, :deconstruct_keys
end
class Below < S
  public :deconstruct, :deconstruct_keys
end
class Under < S
end
class Ary < Array
  private :deconstruct
end
class Hsh < Hash
  private :deconstruct_keys
end
module Hide
  private
  def deconstruct = [1, 2]
  def deconstruct_keys(keys) = {a: 1}
end
Pre = Struct.new(:a, :b) { prepend Hide }

def arr(x)
  case x
  in [a, b] then [:array, a, b]
  end
rescue NoMatchingPatternError => e
  e.class
end

def key(x)
  case x
  in {a:} then [:hash, a]
  end
rescue NoMatchingPatternError => e
  e.class
end

def arms(x)
  case x
  in [a] then [:one, a]
  in [a, *rest] then [:rest, a, rest]
  in [*, 2, *] then :find
  in {b: Integer => b} then [:b, b]
  else :none
  end
end

def pred(x) = [(x in [_, _]), (x in {a: Integer}), (x in [1, 2] | {b: 2}), (x in [*, 2, *]), (x in {})]

p arr(S.new(1, 2)), key(S.new(1, 2))
all = [S.new(1, 2), T.new(1, 2), U.new(a: 1, b: 2), V.new(1, 2), W.new(1, 2), X.new(1, 2), D.new(1, 2), C.new(1, 2),
       Below.new(1, 2), Under.new(1, 2), Ary.new([1, 2]), Hsh.new.merge!({a: 1, b: 2}), Pre.new(1, 2), [1, 2], {a: 1, b: 2}, nil]
all.each { |x| p [arr(x), key(x), arms(x), pred(x)] }

# The pattern's constant, and a subject of one class.
def s_arr(x)
  case x
  in S[a, b] then [:q, a, b]
  in S(a:) then [:qk, a]
  in S then :s
  else :other
  end
end
p s_arr(S.new(1, 2)), s_arr(Below.new(3, 4)), s_arr([1, 2])
v = V.new(3, 4)
case v
in V[a, b] then p [:no, a, b]
in V(a:, b:) then p [:keys, a, b]
end
c = C.new(3, 4)
case c
in [a, b] then p [:no, a, b]
in {a:} then p [:no, a]
else p :hidden
end

# A class above whose method is public, held beside one below that hides it.
Open = Struct.new(:a, :b)
class Closed < Open
  private :deconstruct
end
def either(x)
  case x
  in [a, b] then [a, b]
  in {a:} then a
  end
end
p either(Open.new(5, 6)), either(Closed.new(7, 8))

# Inside another pattern.
def nested(x)
  case x
  in {k: [a, b]} then [1, a, b]
  in {k: {a:}} then [2, a]
  in [[a, b], n] then [3, a, b, n]
  in [S => s, n] then [4, s.a, n]
  else :none
  end
end
p nested({k: S.new(1, 2)}), nested({k: V.new(1, 2)}), nested([S.new(1, 2), 9]), nested([X.new(1, 2), 9])

# The message names the method the subject does not respond to.
begin
  S.new(1, 2) => [a, b]
rescue NoMatchingPatternError => e
  puts e.message
end
begin
  S.new(1, 2) => {a:}
rescue NoMatchingPatternError => e
  puts e.message
end

# An object itself may not match its private method either.
Own = Struct.new(:a) do
  private :deconstruct
  def me
    case self
    in [a] then [:arr, a]
    in {a:} then [:key, a]
    end
  end
end
p Own.new(4).me
