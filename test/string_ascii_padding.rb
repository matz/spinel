def show_padding(s)
  p [s.bytes, s.encoding.name]
end

s = (+"A").force_encoding("US-ASCII")
high = (+"é").force_encoding("US-ASCII")
show_padding(s.center(4))
show_padding(s.rjust(3, ".".b))
show_padding(s.ljust(3, "é"))
show_padding(s.center(4, "é".b))
show_padding(high.center(4))
show_padding("a".ljust(4, high))
show_padding(high.rjust(3, high))
begin
  high.ljust(0, "é")
rescue Encoding::CompatibilityError => error
  puts error.message
end
