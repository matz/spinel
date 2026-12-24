# clamp with one argument that is no Range is a TypeError naming what it got
def msg
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
msg { 5.clamp(1) }
msg { 5.clamp(nil) }
msg { 5.clamp("a") }
msg { 5.clamp(:a) }
msg { 5.clamp(true) }
msg { 5.clamp([1, 2]) }
msg { 5.clamp(1.5) }
msg { 5.clamp(a: 1) }
msg { 5.clamp("a".."b") }
msg { 5.0.clamp(1) }
msg { 1r.clamp(1) }
msg { (2**70).clamp(1) }
msg { "a".clamp("b") }
msg { :a.clamp(:b) }
msg { Time.at(0).clamp(1) }
msg { 5.clamp((puts "argument"; 1)) }

class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = n <=> other.n
end
msg { Ver.new(1).clamp(Ver.new(2)) }
msg { Ver.new(1).clamp(3) }
msg { Ver.new(1).clamp(nil) }

class Own
  include Comparable
  def <=>(other) = 0
  def clamp(x) = [:own, x]
end
msg { Own.new.clamp(2) }
msg { 5.clamp(1..3) }
msg { 5.clamp(7..) }
msg { "a".clamp("b".."c") }
msg { 5.clamp(1, 3) }
