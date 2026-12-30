require_relative "string_concat"

text = +"a"
p StringConcat.add(text, "b\0c").equal?(text), text
p StringConcat.add(text, text), text
p StringConcat.add(+"", 233), StringConcat.add(+"", 65)
class Word
  def to_str = "ok"
end
p StringConcat.add(+"_", Word.new)
def attempt
  p yield
rescue TypeError, RangeError, FrozenError, Encoding::CompatibilityError => e
  p e.class
end
attempt { StringConcat.add(+"a", nil) }
attempt { StringConcat.add(+"a", -1) }
attempt { StringConcat.add("x".freeze, "y") }
attempt { StringConcat.add(+"é", "\xff".b) }
