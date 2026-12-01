# A `#` in a pack or unpack template starts a comment to the end of the
# line: its letters are no directives.
p [0, 1].pack("C # first byte\nC")
p "\x00\x01".unpack("C # first\nC")
p "\x00\x01".unpack1("C # U a\n")
p [65, 66].pack("U # a code point\nU")
p [1, 2].pack("s # short\n s")
p [1.5].pack("e # float, little\n")
p "AB".unpack("a # one\na")
p ["abc"].pack("a3 # rest\n")
