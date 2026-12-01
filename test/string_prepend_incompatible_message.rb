# String#prepend of a String whose high bytes are in another encoding raises
# Encoding::CompatibilityError with the receiver's encoding first, as `<<`
# does: a local, an instance variable, a global, a boxed receiver, the value
# form and two arguments.
def t(label)
  yield
  puts "#{label}: ok"
rescue Encoding::CompatibilityError => e
  puts "#{label}: #{e.message}"
end

class Holder
  def initialize
    @s = +"é"
  end

  def go
    @s.prepend("\xFF".b)
  end
end

t("local") { s = +"é"; s.prepend("\xFF".b) }
t("local binary receiver") { s = "\xFF".b; s.prepend("é") }
t("value") { s = +"é"; x = s.prepend("\xFF".b); p x }
t("ivar") { Holder.new.go }
$g = +"é"
t("global") { $g.prepend("\xFF".b) }
t("boxed") { s = [+"é", 1][0]; s.prepend("\xFF".b) }
t("two args") { s = +"é"; s.prepend("a", "\xFF".b) }
t("splat") { s = +"é"; a = ["\xFF".b]; s.prepend(*a) }

s = +"é"
s.prepend("ab".b)
p [s, s.encoding]
b = "\xFF".b
b.prepend("ab")
p [b, b.encoding]
