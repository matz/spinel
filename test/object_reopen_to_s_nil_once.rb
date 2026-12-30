# A reopened Object#to_s that gives no String runs once for puts of a
# bare Object.new, and puts prints Object's default text.
$calls = 0
class Object
  def to_s
    $calls += 1
    nil
  end
end
require "stringio"
o = Object.new
out = StringIO.new
$stdout = out
puts o
$stdout = STDOUT
p out.string.sub(/0x\h+/, "ADDR")
p $calls
