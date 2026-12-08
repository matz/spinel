# A method returning `o.to_ary` or `o.to_a` of a boxed parameter answers the
# Array it was given, as CRuby's Array#to_ary returns self: Active Support's
# Array.wrap. A typed Array (of Strings, Integers or Floats) passed in came
# back as a copy, so `equal?` was false.
class Array
  def self.wrap(object)
    if object.nil?
      []
    elsif object.respond_to?(:to_ary)
      object.to_ary || [object]
    else
      [object]
    end
  end
end

def as_list(o)
  return o.to_a if o.is_a?(Array)
  [o]
end

def by_case(o)
  case o
  when nil then []
  when Array then o.to_ary
  else [o]
  end
end

strs = %w(foo bar)
ints = [1, 2]
floats = [1.5, 2.5]
mixed = [1, "a"]
syms = [:x]
p Array.wrap(strs).equal?(strs), Array.wrap(ints).equal?(ints), Array.wrap(floats).equal?(floats)
p Array.wrap(mixed).equal?(mixed), Array.wrap(syms).equal?(syms)
p Array.wrap(nil), Array.wrap(1), Array.wrap("s"), Array.wrap({ a: 1 })
p as_list(strs).equal?(strs), as_list(ints).equal?(ints), as_list(3)
p by_case(strs).equal?(strs), by_case(ints).equal?(ints), by_case(nil), by_case(:k)

p Array.wrap(strs).map(&:upcase), Array.wrap(floats).sum, by_case(ints).size
