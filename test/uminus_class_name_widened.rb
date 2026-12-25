# -s on a String built from a class name held with other types (here a
# Float on a branch that never runs) is the deduplicated String, and it is
# not the same object as a literal of the same contents.
class Label; end
name = Label.name
p (-name.dup.concat("a", "é")).equal?("Labelaé")
name = 1.0 / 0 if ARGV.size > 99
p (-name.dup.concat("a", "é")) == "Labelaé", (-name.dup).equal?(-"Label")
