# A fresh `when` pattern is held while its subject is boxed for Object#===.
class Object
  def ===(o) = !o.nil? && self.class == C
end
class C; end
class D; end
[Rational(1, 3), Time.at(0)].each do |v|
  3.times do
    case v
    when C.new then puts "C"
    else puts "no"
    end
    case v
    when [C.new, D.new][ARGV.size] then puts "boxed C"
    else puts "no"
    end
  end
end
r = Rational(1, 2)
case r
when C.new then puts "rational"
end
t = Time.at(5)
case t
when C.new then puts "time"
end
case [1]
when [C.new, D.new][ARGV.size] then puts "array"
else puts "not an array"
end
