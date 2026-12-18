# A block given to define_singleton_method on an object or a class, or to
# define_method somewhere other than straight in a class body, takes keyword
# parameters as a method does. They were dropped: the body read each as nil,
# and a call that passed one raised ArgumentError.

# on a local, with the other kinds of parameter around them
o = Object.new
k = 7
o.define_singleton_method(:all) { |b, c = k, *d, e: k, **f, &g| [b, c, d, e, f, g && g.call] }
p o.all(1)
p o.all(1, 2, 3, 4, e: 5, z: 6) { 8 }

# a required one, with next and return
o.define_singleton_method(:req) do |n:|
  next :big if n > 3
  return :one if n == 1
  n
end
p o.req(n: 9), o.req(n: 1), o.req(n: 2)
begin
  o.req
rescue ArgumentError => e
  puts e.message
end

# the call's value, and what reflection says
p(o.define_singleton_method(:val) { |e: 4| e })
p o.method(:val).parameters, o.respond_to?(:val)

# on a constant: an object, a class, a class in a module
OBJ = Object.new
OBJ.define_singleton_method(:r) { |e: 4| e }
p OBJ.r, OBJ.r(e: 5)
module M
  class D; end
end
M::D.define_singleton_method("r") { |b, e: 4| [b, e] }
p M::D.r(1), M::D.r(1, e: 5)
X = Class.new
X.define_singleton_method(:r) { |e: 4| e }
p X.r, X.r(e: 5)

# on an object with state and a method to override
class Greeter
  def initialize(name)
    @name = name
  end

  def hi(mark: ".") = "hi #{@name}#{mark}"
end
a = Greeter.new("ann")
a.define_singleton_method(:hi) { |mark: "!", loud: false| loud ? super(mark: mark).upcase : super(mark: mark) }
puts a.hi, a.hi(loud: true), a.hi(mark: "?"), Greeter.new("bob").hi

# in a method, on a local and on an instance variable
class Maker
  def local
    x = Object.new
    x.define_singleton_method(:r) { |e: 4| e }
    [x.r, x.r(e: 5)]
  end

  def ivar
    @x = Object.new
    @x.define_singleton_method(:r) { |e: 4| e * 2 }
    [@x.r, @x.r(e: 5)]
  end
end
p Maker.new.local, Maker.new.ivar

# in a class body, under a condition or on a written self
class Cond
  if true
    define_method(:q) { |e: 4| [:q, e] }
    define_singleton_method(:s) { |e: 4| [:s, e] }
  end
  self.define_method(:t) { |e: 4| [:t, e] }
  class << self
    define_method(:u) { |e: 4| [:u, e] } if true
  end
end
p Cond.new.q, Cond.new.q(e: 1)
p Cond.s, Cond.s(e: 2)
p Cond.new.t, Cond.new.t(e: 3)
p Cond.u, Cond.u(e: 4)

# a definition that never runs defines nothing
n = Object.new
n.define_singleton_method(:r) { |e: 4| e } if false
p n.respond_to?(:r)
