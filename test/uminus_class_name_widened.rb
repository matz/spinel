# -s on a String built from a class name held with other types (here a
# Float on a branch that never runs) is the deduplicated String, equal to
# its contents. A class name is US-ASCII, so -s of it is not the same
# object as -s of a UTF-8 literal with the same bytes.
class Label; end
name = Label.name
name = 1.0 / 0 if ARGV.size > 99
p (-name.dup.concat("a", "é")) == "Labelaé", (-name.dup).equal?(-"Label")
