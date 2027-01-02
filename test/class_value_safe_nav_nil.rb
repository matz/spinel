# `&.` on a class value that may be nil: a nil one answers nil and evaluates
# no argument, for a writer and for any other class method.
class A
  attr_reader :q

  def initialize(q = 1)
    @q = q
  end

  def self.x=(v)
    puts "A.x= #{v.inspect}"
    :writer
  end

  def self.int(v = 1) = v + 1
  def self.sym = :a
  def self.flag = true
  def self.span = (1..2)
  def self.list = [1, 2, 3]
  def self.me = self

  def self.each2
    yield 1
    yield 2
    :each
  end

  def up = self.class&.int(2)
end

class B
  def self.x=(v)
    puts "B.x= #{v.inspect}"
    nil
  end

  def self.int(v = 1) = v + 10
  def self.sym = :b
end

def arg(v)
  puts "arg"
  v
end

# the value of an assignment, by the kind of what is assigned
def int(k = nil) = k&.x = 3
def float(k = nil) = k&.x = 1.5
def string(k = nil) = k&.x = "s"
def symbol(k = nil) = k&.x = :s
def bool(k = nil) = k&.x = true
def array(k = nil) = k&.x = []
def hash(k = nil) = k&.x = { "a" => 1 }
def range(k = nil) = k&.x = (1..3)
def klass(k = nil) = k&.x = String
def call(k = nil) = k&.x = arg(4)

p int(A), int(B), int
p float(A), float
p string(A), string
p symbol(A), symbol
p bool(A), bool
p array(A), array
p hash(A), hash
p range(A), range
p klass(A), klass
p call(A), call

def statement(k = nil)
  k&.x = arg(5)
  :done
end
p statement(A), statement(B), statement

# the variable a receiver changes
class Run
  def flip(k)
    @n = 5
    k
  end

  def go(k = nil)
    @n = 1
    p(flip(k)&.x = @n)
  end
end
Run.new.go(A)
Run.new.go

# a class held in an instance variable and a global
class Holder
  attr_accessor :k

  def put(v) = @k&.x = v
end
h = Holder.new
p h.put(1)
h.k = B
p h.put(2)
$k = ARGV.empty? ? nil : A
p(($k&.x = 1))

# any other method
def sym(k = nil) = k&.sym
def flag(k = nil) = k&.flag
def span(k = nil) = k&.span
def sum(k = nil) = (k&.int(arg(1)) || 0) + 1
def chain(k = nil) = k&.me&.list&.map { |v| v * 2 }&.first
def block(k = nil) = k&.each2 { |v| p v }
def made(k = nil) = k&.new(7)&.q
def named(k = nil) = [k&.name, k&.respond_to?(:int), k&.then { |c| c.int }]

p sym(A), sym(B), sym
p flag(A), flag
p span(A), span
p sum(A), sum(B), sum
p chain(A), chain
p block(A), block
p made(A), made
p named(A), named
p A&.int(3), A.new.up

# a reopened builtin class, named by a constant or held in a variable
class Integer
  def self.acc=(v)
    "not #{v}"
  end
  def self.sym = :sym
  def self.flag = true
  def self.twice(v)
    yield v
    yield v
  end
end

def builtin(k = nil) = [k&.sym, k&.flag, (k&.acc = 4)]

p((Integer&.acc = 3), Integer&.sym, Integer&.flag)
Integer&.twice(5) { |v| p v }
p builtin(Integer), builtin

# tap, then and itself, also as statements
class Plain
  def self.go(v) = v
end

def blocks(k = nil)
  k&.tap { puts "tap" }
  k&.then { |c| p c }
  p k&.itself
  p k&.then { |c| c.go(6) }
end

Plain&.tap { puts "constant" }
p Plain&.then { |c| c.go(7) }
blocks(Plain)
blocks

# the call at the root of a constant path runs once under the guard
class Outer
  class Inner
    def self.x=(v)
      p [:x, v]
    end
    def self.go(v) = v
  end
  class Mid
    Same = Inner
  end
end

def outer
  puts "outer"
  Outer
end

outer::Inner&.x = 1
p(outer::Inner&.x = 2)
p(outer::Mid::Same&.x = 3)
p outer::Inner&.go(4)
