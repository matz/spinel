# Both methods check a replacement in the receiver's encoding.
s = [255].pack("C")
rep = [195, 169].pack("C*")
p s.scrub(rep).bytes
p s.scrub!(rep).bytes
begin
  p [255].pack("C").scrub("\u00e9").bytes
rescue Encoding::CompatibilityError => e
  p e.class
end

# Reading the remaining bytes sees in-place edits, but growing the
# receiver during a callback interrupts the walk.
t = +"a\xffb"
p t.scrub { t.setbyte(2, 90); "?" }
begin
  p t.scrub { t << "x"; "?" }
rescue RuntimeError => e
  p e.message
end
p s.scrub { raise "binary bytes cannot be invalid" }.bytes
