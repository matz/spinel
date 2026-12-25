# An undef of an Enumerable method in a class that includes Enumerable
# takes the method away, as in CRuby. Other Enumerable methods still answer.
class UeC
  include Enumerable
  def each; yield 1; yield 2; end
  undef reduce
  def a; reduce(0) { |x, y| x + y }; end
  def b; reduce(0, :+); end
  def c; self.reduce(0, :+); end
  def d; inject(0, :+); end
end
o = UeC.new
%i[a b c d].each do |m|
  begin; p o.send(m); rescue NoMethodError => e; p [m, e.name]; end
end
begin; p o.reduce(0, :+); rescue NoMethodError => e; p e.name; end
begin; p o.reduce(0) { |x, y| x + y }; rescue NoMethodError => e; p e.name; end
begin; p o.reduce; rescue NoMethodError => e; p e.name; end
p o.map { |x| x * 10 }

class UeBase; include Enumerable; def each; yield 3; yield 4; end; end
class UeSub2 < UeBase; undef_method :map; def run = map { |x| x }; end
p UeBase.new.map { |x| x }
begin; p UeSub2.new.map { |x| x }; rescue NoMethodError => e; p e.name; end
begin; p UeSub2.new.run; rescue NoMethodError => e; p e.name; end
p UeSub2.new.select { |x| x > 3 }
p UeSub2.new.to_a

class UeE; include Enumerable; def each; yield 1; end; undef each; end
e = UeE.new
p e.first(0)
p e.take(0)
p e.each_slice(2).class
