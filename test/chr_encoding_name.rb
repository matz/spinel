begin
  p 65.chr("no-such-encoding")
rescue ArgumentError => e
  p e.message
end
begin
  p (-1).chr("no-such-encoding")
rescue RangeError => e
  p e.message
end
p 65.chr("internal").bytes
p 65.chr("external").bytes
