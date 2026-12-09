# Proc#binding.receiver answers the self the proc's block was made in:
# main at the top level, the object in an instance method, the class in a
# class body or a class method, and the maker's self in a block nested in
# another block, whatever runs the proc later. A proc no block of the
# program made (Symbol#to_proc, a curry) raises CRuby's ArgumentError; a
# Method's proc answers the Method's receiver.
def take(&b) = b

top = take { 1 }
p top.binding.receiver.equal?(self)
p top.binding.receiver.to_s
p (->(x) { x }).binding.receiver.to_s

class Widget
  attr_reader :name
  def initialize(name) = @name = name
  def maker = proc { 1 }
  def nested = [1].map { take { 2 } }.first
  def lam = ->(x) { x }
  def self.factory = proc { 3 }
  BODY = proc { 4 }
end

w = Widget.new("w")
p w.maker.binding.receiver.equal?(w)
p w.maker.binding.receiver.name
p w.nested.binding.receiver.equal?(w)
p w.lam.binding.receiver.name
p Widget.factory.binding.receiver
p Widget::BODY.binding.receiver

module Scope
  KEPT = proc { 5 }
end
r = Scope::KEPT.binding.receiver
p r, r.is_a?(Module), r.equal?(Scope)

def adopt(block) = block.binding.receiver
p adopt(w.maker).name
p adopt(top).to_s

table = { a: w.maker, b: top }
p table[:a].binding.receiver.name
p table[:b].binding.receiver.to_s
p w.maker.dup.binding.receiver.name

other = Widget.new("o")
pr = w.maker
other.instance_exec(&pr)
p pr.binding.receiver.name

def sym_binding(&b)
  b.binding.receiver
rescue ArgumentError => e
  "#{e.class}: #{e.message}"
end
p sym_binding(&:upcase)

p w.method(:name).to_proc.binding.receiver.name
held = { m: w.method(:name) }
p held[:m].to_proc.binding.receiver.name

begin
  ->(a, b) { a }.curry.binding.receiver
rescue ArgumentError => e
  p [e.class, e.message]
end

Point = Struct.new(:x) do
  def mk = proc { x }
end
pt = Point.new(7)
p pt.mk.binding.receiver.x
p sym_binding(&{ a: 1 })

# a proc made in a value-type class's initialize, whose self is the struct
class Vec2
  def initialize(x, y)
    @x = x
    @y = y
    made = proc { 1 }
    puts made.binding.receiver.class
  end
  def sum = @x + @y
end
p Vec2.new(3, 4).sum

# `&.binding` on nil is nil; a `.receiver` after it that is no `&.` raises
def nil_or_proc(i) = [nil, proc { 1 }][i]
nx = nil_or_proc(0)
p nx&.binding&.receiver
begin
  nx&.binding.receiver
rescue NoMethodError => e
  puts e.message
end
p nil_or_proc(1)&.binding&.receiver.to_s
mixed = { a: nil, b: proc { 2 } }
p mixed[:a]&.binding&.receiver
p mixed[:b]&.binding&.receiver.to_s
begin
  mixed[:a]&.binding.receiver
rescue NoMethodError => e
  puts e.message
end

# a Method bound to a boxed Float keeps the whole Float as its receiver
class Object
  def tagme = "t"
end
def float_or_str(i) = [1.5, "s", 3][i]
um = Object.instance_method(:tagme)
p um.bind(float_or_str(0)).to_proc.binding.receiver
p um.bind(float_or_str(2)).to_proc.binding.receiver
