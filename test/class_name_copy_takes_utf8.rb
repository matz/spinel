# A class name is US-ASCII; a copy of it that takes other characters is a
# UTF-8 String, and interns as one.
class Label; end
name = Label.name
p (-name.dup.concat("a", "é")).equal?("Labelaé")
p (-name.dup.concat("aé")).equal?("Labelaé")
q = name.dup.concat("a", "é")
p q.encoding
z = -q
p z.encoding, z.equal?("Labelaé"), z.equal?(-q), z == "Labelaé"
name = 1.0 / 0 if ARGV.size > 99
