b = "\xff\xfeab".b
puts b.rjust(8, "x").encoding
puts b.ljust(8, "x").encoding
puts format("%s".b, b).encoding
puts ("%s".b % [b]).encoding
