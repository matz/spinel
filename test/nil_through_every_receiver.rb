# A nil that a call hands on, or gets back, where its receiver may be one of several classes: each class's method is
# run with it, not the first one's alone.
def t = (yield rescue $!.message)

# a default argument handed on
class Parser
  def greet = "hi"
end
class A
  def take(pr) = pr.greet
end
class B
  def take(pr) = pr.greet
end
class C
  def take(pr) = pr.greet
end
def make(x, pr = nil) = x.take(pr)
p t { make(A.new, Parser.new) }, t { make(B.new, Parser.new) }, t { make(B.new) }, t { make(C.new) }, t { make(A.new) }

# the same, where the receiver is a class
class Reader
  def read = "line"
end
class D
  def self.open(r) = r.read
end
class E
  def self.open(r) = r.read
end
KINDS = [D, E]
def open_kind(i, r = nil) = KINDS[i].open(r)
p t { open_kind(0, Reader.new) }, t { open_kind(1, Reader.new) }, t { open_kind(1) }, t { open_kind(0) }

# a class and its subclass
class Sheet
  def name = "sheet"
end
class F
  def self.show(s) = s.name
end
class G < F
  def self.show(s) = s.name
end
def show(k, s = nil) = k.show(s)
p t { show(F, Sheet.new) }, t { show(G, Sheet.new) }, t { show(G) }

# an object or a class
class Word
  def text = "word"
end
class H
  def say(w) = w.text
end
class I
  def self.say(w) = w.text
end
def say(x, w = nil) = x.say(w)
p t { say(H.new, Word.new) }, t { say(I, Word.new) }, t { say(I) }

# what each answers
class Leaf
  def size = 1
end
class J
  def pick(n) = n > 0 ? Leaf.new : Leaf.new
end
class K
  def pick(n) = n > 0 ? Leaf.new : nil
end
def size_of(x, n) = x.pick(n).size
p t { size_of(J.new, 0) }, t { size_of(K.new, 1) }, t { size_of(K.new, 0) }

class Twig
  def length = 2
end
class L
  def self.grow(n) = n > 0 ? Twig.new : Twig.new
end
class M
  def self.grow(n) = n > 0 ? Twig.new : nil
end
GROWERS = [L, M]
def length_of(i, n) = GROWERS[i].grow(n).length
p t { length_of(0, 0) }, t { length_of(1, 1) }, t { length_of(1, 0) }

# what each yields
class Coin
  def worth = 5
end
class N
  def each_coin(c) = yield(c)
end
class O
  def each_coin(c) = yield(c)
end
def worth_of(x, c = nil) = x.each_coin(c) { |q| q.worth }
p t { worth_of(N.new, Coin.new) }, t { worth_of(O.new, Coin.new) }, t { worth_of(O.new) }
