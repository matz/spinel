class Pair
  def self.===(obj)
    puts "check"
    obj.is_a?(Pair)
  end

  def deconstruct
    puts "deconstruct"
    [1, "x"]
  end
end

class Other
  def self.===(obj)
    puts "reject"
    false
  end
end

pair = Pair.new
case pair
in Pair[1, "x"] | Other[2, "y"] then puts :first
else puts :miss
end
case pair
in Other[1, "x"] | Other[1, "x"] then puts :unexpected
else puts :rejected
end
case pair
in Pair[2, "y"] | Pair[1, "x"] then puts :second
else puts :miss
end
case pair
in Pair[0, _] | Other[1, _] then puts :unexpected
in Pair[1, _] then puts :later
end
