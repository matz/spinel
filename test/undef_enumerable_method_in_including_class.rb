# An undef of an Enumerable method (or of each) in a class that includes
# Enumerable takes the method away, as in CRuby.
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
  begin; p o.send(m); rescue NoMethodError => e; p [m, e.class]; end
end
begin; p o.reduce(0, :+); rescue NoMethodError => e; p e.class; end
begin; p o.reduce(0) { |x, y| x + y }; rescue NoMethodError => e; p e.class; end
begin; p o.reduce; rescue NoMethodError => e; p e.class; end
p o.map { |x| x * 10 }

class UeBase; include Enumerable; def each; yield 3; yield 4; end; end
class UeSub < UeBase; undef_method :each; end
class UeSub2 < UeBase; undef_method :map; end
s = UeSub.new
t = {
  map: -> { s.map { |x| x + 1 } },
  to_a: -> { s.to_a },
  sum: -> { s.sum },
  min: -> { s.min },
  first: -> { s.first },
  include: -> { s.include?(3) },
  sort: -> { s.sort },
  slice: -> { s.each_slice(2).to_a },
  sel: -> { s.select { |x| x > 3 } },
  reduce: -> { s.reduce(:+) },
}
t.each { |k, f| begin; puts "#{k}: #{f.call.inspect}"; rescue NoMethodError => e; puts "#{k}: NoMethodError"; end }
p UeBase.new.map { |x| x }
begin; p UeSub2.new.map { |x| x }; rescue NoMethodError => e; puts "map: NoMethodError"; end
p UeSub2.new.select { |x| x > 3 }
