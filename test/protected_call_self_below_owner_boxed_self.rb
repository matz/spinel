# A protected method of a subclass of Numeric or Array, called from a method of
# a reopened Numeric or Array, where self is any value of the class: the call
# runs for a self that is an instance of the subclass, and raises
# NoMethodError for any other.
class Numeric
  def probe(o) = o.secret
end

class Money < Numeric
  def initialize(v) = (@v = v)

  protected
  def secret = @v
end

class Array
  def aprobe(o) = o.asecret
end

class Bag < Array
  protected
  def asecret = size
end

[5, 2.5, Money.new(1)].each do |s|
  r = begin
    s.probe(Money.new(3)).inspect
  rescue NoMethodError => e
    e.class
  end
  puts "#{s.class} probe: #{r}"
end

[[1], Bag.new([1])].each do |s|
  r = begin
    s.aprobe(Bag.new([1, 2])).inspect
  rescue NoMethodError => e
    e.class
  end
  puts "#{s.class} aprobe: #{r}"
end
