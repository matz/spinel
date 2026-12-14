# spinel: gc-stress
# A String subclass operator copies both instances' bytes: the first copy
# stays live while the second is made.
class Name < String; end
a = Name.new("left-")
b = Name.new("right")
p a + b
p a <=> b
p b <=> a
