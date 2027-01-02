# An Array subclass's walk with a with_index block raises NoMethodError where
# the program took Enumerator#with_index away: the block does not run.
class Enumerator
  undef_method :with_index
end

class L < Array; end

l = L.new([3, 4])
begin
  p l.map.with_index { |x, i| puts "ran"; x * i }
rescue NoMethodError => e
  p e.class
end
p l.map.each_with_index { |x, i| x * i }
