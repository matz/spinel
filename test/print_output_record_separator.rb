print "before"
puts
$\ = "|\n"
print "a"
print "b", "c"
$stdout.print "d"
STDOUT.print "e"
puts "p"
x = print("z")
p x
$\ = nil
print "q\n"
$\ = "!"
print "r"
$stdout.puts
