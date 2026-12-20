# frozen_string_literal: false
# Literals of a file that says `false` are mutable, as CRuby makes them.

def build(n)
  s = "row:"
  s << n.to_s
  s
end

p build(1), build(2)
p "a".frozen?, "a#{1}".frozen?
