# A class's own send runs the block of send(word, name) { }, where the word is known only at run time.
class K
  def self.send(a, b) = yield(a, b)
  def foo = 1
  def self.go(n)
    v = n == 0 ? :private : :public
    send(v, :foo) { |a, b| [a, b] }
  end
end
p K.go(0)
p K.new.foo
class L
  def foo = 2
  def self.go(n)
    v = n == 0 ? :private : :public
    send(v, :foo) { |a, b| [a, b] }
  end
end
L.go(1)
p L.new.foo
module M
  def __send__(a, b) = yield(b, a)
end
class N
  extend M
  def foo = 3
  def self.go(n)
    v = n == 0 ? :private : :public
    __send__(v, :foo) { |a, b| [a, b] }
  end
end
p N.go(0)
p N.new.foo
