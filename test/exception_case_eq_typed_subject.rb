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
