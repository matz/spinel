# A method that changes a String, called straight on what `super` answers,
# changes that String, also where the answer may be nil.
require 'stringio'

class Name
  def initialize(s) = @s = s
  def pick(on) = on ? @s : nil
  def same(s, on: true) = on ? s : nil
  def text = @s
end

class Loud < Name
  def pick(on) = super(on).upcase!
  def same(s, on: true) = super << "!"
  def text = super.concat("?")
end

s = +"ab"
l = Loud.new(s)
p l.pick(true), s
p l.text, s
begin
  l.pick(false)
rescue NoMethodError => e
  puts e.message
end
t = +"x"
p l.same(t).equal?(t), t

class Safe < Name
  def pick(on)
    super&.upcase!
    super&.replace("new")
  end
end
s = +"ab"
p Safe.new(s).pick(true), s, Safe.new(s).pick(false), s

class Shout < StringIO
  def read(n, buf) = super(n, buf).upcase!
  def gets(*a) = super << "."
end
b = +"zz"
io = Shout.new(+"abc\ndef")
r = io.read(2, b)
p b, r.equal?(b), io.gets, io.string
