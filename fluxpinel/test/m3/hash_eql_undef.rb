# Hash#eql? with a nested value whose class undefines eql?: NoMethodError, or
# the method_missing of the class, as the direct call and the Method route answer
def t
  p yield
rescue NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

class UA < Array; undef_method :eql?; end
class UH < Hash; undef_method :eql?; end
class UB < Array
  undef_method :eql?
  def method_missing(n, *a) = n == :eql? ? :mm : super
end
class UC; undef_method :eql?; def method_missing(n, *a) = :mm; end
class HS < Hash; end
class NA < Array; def eql?(o) = false; end

t { {a: UA[1]}.eql?({a: UA[1]}) }
t { {a: UB[1]}.eql?({a: UB[1]}) }
t { {a: UH[1, 2]}.eql?({a: UH[1, 2]}) }
t { Hash.instance_method(:eql?).bind_call({a: UA[1]}, {a: UA[1]}) }
t { Hash.instance_method(:eql?).bind_call(HS[a: UB[1]], HS[a: UB[1]]) }
t { Hash.instance_method(:eql?).bind_call(HS[a: NA[1]], HS[a: NA[1]]) }
t { UC.new.eql?(1) }
t { UC.new.send(:eql?, 1) }
t { {a: UC.new}.eql?({a: UC.new}) }

# a typed Hash (named_captures) on the Method route and through super
md = /(?<a>x)(?<b>y)/.match("xy")
class HE < Hash
  def eql?(o) = super
end
he = HE.new
he["a"] = "x"
he["b"] = "y"
t { Hash.instance_method(:eql?).bind_call(he, md.named_captures) }
t { Hash.instance_method(:eql?).bind_call(md.named_captures, he) }
t { he.eql?(md.named_captures) }
t { md.named_captures.eql?(he) }
t { Hash.instance_method(:eql?).bind_call(md.named_captures, { "a" => "x", "b" => "y" }) }
