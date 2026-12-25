# spinel: gc-stress
# A generator's ensure runs where the == of a search raises.
class Integer
  def ==(o)
    raise "boom" if equal?(2)
    o.equal?(self)
  end
end
class U; def ==(o) = raise("ub"); end
def gen
  Enumerator.new { |y| begin; y << 1; y << 2; y << 3; ensure; puts "ens"; end }
end
def ug
  Enumerator.new { |y| begin; y << U.new; y << 3; ensure; puts "uens"; end }
end
[:find_index, :include?, :count].each do |m|
  [gen, ug].each do |g|
    r = begin
      case m when :find_index then g.find_index(9) when :include? then g.include?(9) else g.count(9) end
    rescue => e
      e.message
    end
    p [m, r]
  end
end
p gen.find_index(1)
