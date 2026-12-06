# Assigning $/ changes the default separator of gets, readline(s),
# each_line, lines and chomp, and $/ reads the assigned value.
p $/
p "ab\n".chomp
$/ = "\0"
p $/
p $stdin.gets
p gets
p STDIN.readline
x = "ab\0cd\0"
p x.chomp
y = +"ab\0"
y.chomp!
p y
p x.lines
x.each_line { |l| p l }
p x.each_line.to_a
p "ab\0".chomp("\n")
s = +"|"
$/ = s
s << "x"
p $/, $/.frozen?
p "a|b|".lines
$/ = nil
p $/
p "a\nb\n".chomp
p "a\nb".lines
$/ = ""
p "a\n\n\nb\n".lines
begin
  $/ = 1
rescue TypeError => e
  p e.message
end
$/ = "\n"
p "a\r\n".chomp
p $stdin.readlines
