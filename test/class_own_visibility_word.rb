# A class's own private, public and protected that call Module's with super, and what the super answers.
class K
  def self.private(*n)
    puts "private #{n.inspect}"
    super
  end

  def self.public(n)
    puts "public #{n}"
    x = super
    p x
    x
  end

  def self.protected(*n) = super

  def a = 1
  def b = 2
  def c = 3
  private :a, :b
  public :b
  protected :c
  private def d = 4
  def cc(o) = o.c
end

k = K.new
p((k.a rescue $!.message), k.b, (k.c rescue $!.message), k.cc(K.new), (k.d rescue $!.message))

class L < K
  def e = 5
  def f = 6
  private :e
end
p((L.new.e rescue $!.message), L.new.f)

module Quiet
  def private(*names)
    super
    puts "hid #{names.size}"
  end
end

class M
  extend Quiet
  def a = 1
  private :a
  def b = 2
end
p((M.new.a rescue $!.message), M.new.b)

# one with no super changes nothing
class N
  def self.private(n)
    puts n
  end

  def a = 1
  private :a
  private def b = 2
end
p N.new.a, N.new.b
