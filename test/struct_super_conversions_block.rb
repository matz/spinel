# spinel: not-cruby -- a block can reach Struct#to_h through the bare super, so the member conversion is not taken and the super raises NoMethodError as before, where CRuby answers {x: 2}; what matters is that the block is never dropped for a wrong answer
# A subclass's to_h passes a block to super; the parent's bare super hands it
# on to Struct#to_h. Spinel does not take the member conversion for a to_h
# whose super a block can reach.
class S < Struct.new(:x)
  def to_h
    super
  end
end

class T < S
  def to_h
    super { |k, v| [k, v + 1] }
  end
end

begin
  p T.new(1).to_h
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

# A block given to the Struct's own to_h reaches Struct#to_h the same way.
U = Struct.new(:x) do
  def to_h
    super
  end
end

begin
  p U.new(1).to_h { |k, v| [k, v + 1] }
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end
