# A function of Kernel that takes no block drops one, as does the write of
# an IO: `puts x.map do ... end` gives the block to puts.
puts("a") { raise "never" }
puts [3, 4].first do |x|
  raise "never"
end
print("b\n") { 1 }
p(3) { 4 }
p(Integer("3") { }, Float("1.5") { }, String(3) { }, Array(3) { })
p(format("%d", 3) { }, sprintf("%x", 255) { })
$stdout.puts("c") { }
$stdout.write("d\n") { }
Kernel.puts("e") { }
send(:puts, "f") { }
Kernel.send(:print, "g\n") { }
begin
  raise("h") { }
rescue => e
  p e.message
end

# the block that a method hands on by super
$stderr = $stdout
module Noted
  def warn(message, ...)
    print "noted: "
    super
  end
end
Warning.singleton_class.prepend(Noted)
warn("one") { }
Warning.warn("two\n") { }
class Out
  def puts(*a, &b) = super
  def format(*) = super
  alias say puts
end
Out.new.puts("i") { }
Out.new.say("j") { }
p Out.new.format("%02d", 7) { }

# Kernel#warn is Ruby code in CRuby
p Kernel.instance_method(:warn).parameters
p method(:warn).parameters, Kernel.method(:warn).parameters
p method(:puts).parameters
class Own
  def warn(a, b = 1) = a
end
p Own.new.method(:warn).parameters
