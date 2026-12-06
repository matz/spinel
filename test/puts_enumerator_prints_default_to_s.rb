# puts of an Enumerator prints Object's to_s (class name and address), not its inspect
require "stringio"
def mask(s) = s.sub(/0x\h+/, "0xADDR")

x = [4, 5].each
puts mask(x.to_s)
puts mask("#{x}")
$stdout = StringIO.new
puts x
puts [1, 2].each_slice(1)
puts (1..3).each
s = (1..10).step(3)
puts s
puts (1..10).step(3)
puts [1].each.chain([2])
out = $stdout.string
$stdout = STDOUT
out.each_line { |l| puts mask(l) }
