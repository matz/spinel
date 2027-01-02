# `enum_for` of a private method, walked in a program that runs a stored
# block with another self and has a subclass of Hash: the Enumerator calls
# the method on self, which reaches a private one.
class Lexer
  def run(l) = l.each { |pr| instance_eval(&pr) }
end
class Style < Hash
  def initialize = super()
end

class Theme
  def go
    return enum_for(:go).to_a unless block_given?
    [1].each { |t| yield css(t) }
  end

  def pair = pairs(3, k: 4).to_a + two.map { |x| x * 2 }

  private

  def css(t) = inflate(t).map { |x| x.to_s }.join

  def inflate(t)
    return enum_for(:inflate, t) unless block_given?
    yield t
  end

  def pairs(n, k: 1)
    return to_enum(:pairs, n, k: k) unless block_given?
    yield n, k
  end

  def two
    return enum_for(__method__) unless block_given?
    yield 1
    yield 2
  end
end
p Theme.new.go, Theme.new.pair

class Registry
  def self.all = each_one.to_a
  def self.made(n) = self.new(n)
  def self.sent = self.public_send(:each_one)
  def self.each_one
    return enum_for(:each_one) unless block_given?
    yield 7
  end
  private_class_method :each_one, :new
  def initialize(n) = @n = n
  attr_reader :n
end
p Registry.all, Registry.made(3).n

# from outside, and by public_send on self, they stay closed
[-> { Theme.new.two }, -> { [Theme.new, 1].first.pairs(1) { } }, -> { Registry.each_one },
 -> { Registry.sent }, -> { Registry.new(1) }].each do |l|
  l.call
rescue NoMethodError => e
  puts e.message
end
