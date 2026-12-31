# A pin of a String subclass object with its own == matches as
# String#=== does: by the bytes, without the subclass's ==.
class SS < String
  def ==(o) = true
end
t = SS.new("q")
p ["", "q", 1].map { |v| (v in ^t) ? 1 : 0 }
p [["q"], ["r"]].map { |v| (v in [^t]) ? 1 : 0 }
p [{a: "q"}, {a: "r"}].map { |v| (v in {a: ^t}) ? 1 : 0 }
case "q"
in ^t then p :pin_hit
else p :pin_miss
end
case "r"
in ^t then p :pin_hit
else p :pin_miss
end
