# A `when` arm that holds a rescued exception asks its === (or ==) about a
# subject whose type is known too, whatever the other compares pass.
class Exception
  def !=(o) = :ex
end
class StandardError
  def ===(o) = o != "no"
end
class My < StandardError
  def ===(o) = o.is_a?(String) ? "str" : nil
end
class Eq < ScriptError
  def ==(o) = o == :sym
  def !=(o) = :own
end
def get(k, m = "a")
  raise k, m
rescue Exception => x
  x
end
def try(x, s)
  r = []
  case "ok"
  when x then r << :hit
  else r << :miss
  end
  case :sym
  when 1, x then r << :hit
  else r << :miss
  end
  case 7
  when x then r << :hit
  else r << :miss
  end
  case 1.5
  when x then r << :hit
  else r << :miss
  end
  r << (case s when "zz", x then 1 else 2 end)
end
[IOError, My, Eq, NotImplementedError].each { |k| p try(get(k), "no") }
x, y, z = get(IOError), get(My), get(Eq)
p x === 1, y === 1, z === 1, z == :sym
p x != 1, y != 1, z != 1, [x, z].map { |v| v != 1 }
# The subject is held while the exception's === runs and allocates, for the
# arms after it.
class Busy < StandardError
  def ===(o)
    o = nil
    50.times { |i| "junk #{i}" * 3 }
    false
  end
end
b = get(Busy)
20.times do |i|
  case "sub" + i.to_s
  when b then p :hit
  when "sub7" then p :seven
  when "sub19" then p :last
  end
  case [i, i + 1]
  when b, get(Busy, "m" * 50) then p :hit
  when [7, 8] then p :pair
  end
end
# A String Range is held by its two ends.
class Ends < StandardError
  def ===(o) = o.is_a?(Range) && o.begin == "a7" && o.end == "b7"
end
e = get(Ends)
20.times do |i|
  case ("a" + i.to_s)..("b" + i.to_s)
  when b then p :hit
  when e then p :ends
  end
  r = case ("a" + i.to_s)..("b" + i.to_s) when b then 1 when e then 2 else 3 end
  p r if r != 3
end
