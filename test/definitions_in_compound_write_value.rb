def a() 1 end

x = begin
  alias m a
  m()
end
p x

CONST = 1
y = begin
  class Container
    CONST = 2
  end
  CONST
end
p y, CONST, Container::CONST

z = begin
  class C
    def m() 7 end
  end
  def C.m() 1 end
  C.m
end
p z

w = begin
  class D
    def initialize(a)
      @a = a
    end
    def a = @a
  end
  def make(...)
    D.new(...).a
  end
  [make(*["bar"]), make("baz")]
end
p w

v = if x == 1
  def C.n = 10
  C.n + 1
else
  0
end
p v

u = case x
when 1
  class E
    def self.k = :e
  end
  E.k
end
p u

$g = begin
  def b() 2 end
  alias bb b
  bb
end
p $g

@iv = begin
  class F; end
  def F.f = :f
  F.f
end
p @iv

s = t = begin
  alias o a
  o + 100
end
p s, t
