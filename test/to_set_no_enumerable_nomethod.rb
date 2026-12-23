# to_set on a value with no Enumerable behind it: NoMethodError, not
# the ArgumentError of Set.new
begin; p Object.new.to_set; rescue NoMethodError => e; puts e.message; end
class K; def each; yield 1; end; end
begin; p K.new.to_set; rescue NoMethodError => e; puts e.message; end
class E; include Enumerable; def each; yield 2; end; end
p E.new.to_set
o = ARGV.size > 9 ? [1] : Object.new
begin; p o.to_set; rescue NoMethodError => e; puts e.message; end
x = ARGV.size > 9 ? {a: 1} : [1, 2]
p x.to_set
y = ARGV.size > 9 ? 1 : (1..3)
p y.to_set
z = ARGV.size > 9 ? 1 : {b: 2}
p z.to_set
w = ARGV.size > 9 ? 1 : "s".each_char
p w.to_set
v = ARGV.size > 9 ? 1 : [3].to_set
p v.to_set
p [[1], Object.new, nil].map { |e| begin; e.to_set; rescue NoMethodError => x; x.message; end }
