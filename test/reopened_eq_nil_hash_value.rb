# spinel: gc-stress
# value? on a typed Hash that is nil raises where a primitive's == is reopened.
class Symbol; def ==(o) = o.to_s.eql?(to_s); end
class Box
  attr_accessor :h, :f
  def initialize(n)
    @h = { "a" => 1 } if n > 0
    @f = { 1 => 2.5 } if n > 0
  end
end
def try = yield
def ask(b)
  begin; p b.h.value?(1); rescue NoMethodError => e; puts e.message; end
  begin; p b.h.has_value?(7); rescue NoMethodError => e; puts e.message; end
  begin; p b.f.value?(2.5); rescue NoMethodError => e; puts e.message; end
  begin; p b.f.value?((puts "arg"; 2.5)); rescue NoMethodError => e; puts e.message; end
  begin; p b.h.value?("q"); rescue NoMethodError => e; puts e.message; end
end
ask(Box.new(1))
ask(Box.new(0))
b = Box.new(1); b.h.clear; ask(b)
