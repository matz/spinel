# Hash#< <= > >= given an operand that is no Hash: a program object
# converts through its own #to_hash, anything else is a TypeError.
class HashLike
  def to_hash
    { a: 1, b: 2, c: 3 }
  end
end

h = { a: 1, b: 2 }
o = HashLike.new
p h < o
p h <= o
p h > o
p h >= o
p({ a: 1, b: 2, c: 3 } >= o)

[1, nil, [], "x"].each do |bad|
  [:<, :<=, :>, :>=].each do |op|
    begin
      case op
      when :< then h < bad
      when :<= then h <= bad
      when :> then h > bad
      when :>= then h >= bad
      end
      puts "no error"
    rescue TypeError => e
      puts "#{op} #{e.message}"
    end
  end
end
