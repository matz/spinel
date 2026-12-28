# Marshal.load raises for data that ends inside a value, for another format
# version, for an unknown type and for a link to nothing.
def e = (p yield) rescue p([$!.class, $!.message])
["", "\x04", "\x04\x08", "\x04\x08[", "\x04\x08[\x07i\x06", "\x04\x08\"\x0aab", "\x04\x08:\x0aab", "\x04\x08i\x02\x01",
 "\x04\x08f\x0a1.", "\x04\x08l+\x0a12", "\x04\x08{\x06i\x06", "\x04\x08I\"\x06a", "\x04\x08c\x0aSt", "\x04\x08[\x02\xff",
 "\x03\x08i\x06", "\x04\x09i\x06", "\x04\x07i\x06", "\x05\x00i\x06", "\x04\x08?", "\x04\x08;\x06", "\x04\x08@\x0a", "\x04\x08i\x06rest"].each do |s|
  e { Marshal.load(s) }
end
full = Marshal.dump([1, "héllo", :sym, 1.5, 2**80, {a: [nil, true]}, "x".b, String])
p (0...full.bytesize).map { |n| Marshal.load(full.byteslice(0, n)) rescue $!.class }.tally
