# A program that formats a Float as well as Integers: the float-free calls go
# back to the one String#% body (str_format_literal_no_float.rb has the
# float-free path), and a format that is not a literal keeps the full body.

h = { n: 42, s: "ab" }
puts "%d|%s|%05d" % [h[:n], h[:s], h[:n]]
puts "%.2f / %d" % [2.5, h[:n]]
puts "%e|%g|%G" % [h[:n], 0.5, 1e20]
fmts = ["%d!", "%.1f!", "%s?"]
fmts.each { |f| puts f % [h[:n]] }
