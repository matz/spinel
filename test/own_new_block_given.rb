# A program's own self.new that yields answers by the call: with a block the
# block's value, without one what the method returns for none.
class C
  def self.new(a)
    c = allocate
    return c unless block_given?
    yield c
  end
  def tx; yield self; end
  def v = 3
end

p C.new(1) { 7 }, C.new(1).class
c = C.new(1)
p c.tx { 5 }
p C.new(1) { |x| x.v }, C.new(1).v, C.new(2) { |x| x.class }
list = [C.new(1), C.new(2)]
p list.map(&:v)
@i = C.new(3)
p @i.v, @i.tx { 1 }
pr = proc { |x| x.v + 1 }
p C.new(1, &pr), C.new(2).v
def only_without(&b) = C.new(1, &b)
p only_without.class, only_without.v

class Init
  def initialize(a = 1) = @a = a
  attr_reader :a
  def self.new(a)
    c = super
    return c unless block_given?
    yield c
  end
end
p Init.new(2).a, Init.new(3) { |x| x.a + 1 }

class Dots
  def initialize(a) = @a = a
  attr_reader :a
  def self.new(...)
    c = super(...)
    return c unless block_given?
    yield c
  end
end
p Dots.new(2).a, Dots.new(3) { |x| x.a }

class Kw
  def self.new(a:, b: 2)
    c = allocate
    return [a, b] unless block_given?
    yield a, b
  end
end
p Kw.new(a: 1), Kw.new(a: 3, b: 4) { |x, y| x + y }

class Ens
  def self.new(a)
    c = allocate
    return c unless block_given?
    begin
      yield c
    ensure
      p :done
    end
  end
  def v = 3
end
p Ens.new(1).v
p Ens.new(1) { "s" }

# the block's value may be nil or a number
[1, 2].each { |t| p(C.new(1) { t == 1 ? nil : t }) }
p(C.new(1) { nil }, C.new(1) { 1.5 })

# one forwarder into an ensure
class Fwd
  def self.new(a)
    c = allocate
    return c unless block_given?
    begin
      yield c
    ensure
      p :done
    end
  end
end
def all_with(&b) = Fwd.new(1, &b)
p all_with { 7 }

# a block handed on to initialize, which yields
class Hand
  def self.new(a, &b) = super(a, &b)
  def initialize(a) = @a = block_given? ? yield(3) : a
  attr_reader :a
end
p Hand.new(1) { |x| x + 1 }.a, Hand.new(2) { |x| x.to_s }.a, Hand.new(5).a
