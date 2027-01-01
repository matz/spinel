# The method that a class's or module's to_enum runs reads the arity and parameters of the block its Enumerator's each is
# given, and the Enumerator inspects as the call it stands for.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue Exception => e
  puts "#{n}: #{e.class}: #{e.message}"
end
class Ar
  def self.each(&block)
    yield block.arity
  end
  def self.pair(a, b = 2, &block)
    yield [a, b, block.arity, block.parameters, block.lambda?]
  end
  def self.walk(&b)
    return to_enum(:walk) unless b
    yield b.arity
  end
end
t(1) { r = []; Ar.to_enum.each { |v| r << v }; r }
t(2) { r = []; Ar.to_enum.each { |v, w| r << v }; r }
t(3) { r = []; Ar.to_enum(:pair, 1).each { |v| r << v }; r }
t(4) { Ar.to_enum.next }
t(5) { r = []; Ar.walk.each { |v, w, x| r << v }; r }
t(6) { Ar.to_enum.inspect }
t(7) { Ar.to_enum(:pair, 1).inspect }
t(8) { x = 5; Ar.to_enum(:pair, x, "s").inspect }
t(9) { Ar.walk.inspect }
t(10) { n = 0; e = Ar.to_enum(:pair, (n += 1)); [e.inspect, e.to_a.size, n] }
module Md
  def self.each
    yield 1
  end
  def self.go(a) = to_enum(:with, a, 3)
  def self.with(a, b)
    yield a
    yield b
  end
end
t(11) { [Md.to_enum.inspect, Md.to_enum.to_a] }
t(12) { [Md.go(2).inspect, Md.go(2).to_a] }
e = Ar.to_enum
pr = proc { |v| p v }
e.each(&pr)
def first_of(e)
  e.each { |v, w| return [v, w.inspect] }
end
p first_of(Ar.to_enum)
p(Ar.to_enum.each { |v| break v + 10 })
k = 0
Ar.to_enum.each { |v| next if v > 5; k += v }
p k
p(Ar.to_enum.each { |v| :answer })

# any number of arguments shows in the inspect
class Wide
  def self.many(*a) = yield(a.size)
end
w = Wide.to_enum(:many, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17)
p w.to_a, w
