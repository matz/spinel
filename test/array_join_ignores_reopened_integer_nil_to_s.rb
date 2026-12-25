class Integer; def to_s(*a) = "I"; end
class NilClass; def to_s = "NIL"; end
class Symbol; def to_s = "SYM"; end
m = [1, :a, nil]
puts m.join(",")
puts [[1]].flatten.join
puts m[0..1].join("-")
puts "#{m[0]}|#{m[2]}"
