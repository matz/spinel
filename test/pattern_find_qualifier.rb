class Reject
  def self.===(other)
    puts :checked
    false
  end
end
case [1, 2]
in Reject[*, 2, *] then puts :unexpected
else puts :miss
end
case [[1, 2], 0]
in [Reject[*, 2, *], _] then puts :unexpected
else puts :miss
end
