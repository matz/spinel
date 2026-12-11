# A "print" that defines nothing (a String, an interpolated Symbol, an
# argument to puts) leaves a bare print printing $_
$_ = "ok\n"
tag = "print"
sym = :"#{tag}"
p sym
puts "print"
print
$stdout.print
# nor does a call that defines nothing, with a name known only at run time
Point = Struct.new(:x)
pt = Point.new(tag)
p pt.x
print
