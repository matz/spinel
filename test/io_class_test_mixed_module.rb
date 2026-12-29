# is_a? and Class#=== of an IO handle with a module the program mixes into IO
# or File, which the handle's own list of classes does not hold, and with a
# slot that is a File::Stat or nil: neither is an IO.
module Mine; end
module Fm; end
module Sm; end
module Math; end
class IO
  include Mine
  include Math
end
class File
  include Fm
end
class Struct
  include Sm
end
f = File.open(__FILE__)
p Mine === f, Fm === f, Math === f, f.is_a?(Mine), f.is_a?(Fm), f.kind_of?(Math), f.instance_of?(Mine)
r, w = IO.pipe
p Mine === r, Fm === r, r.is_a?(Mine), w.is_a?(Fm)
g = ARGV.empty? ? nil : f
p Mine === g, IO === g, NilClass === g
p Enumerable === f, Comparable === f, Kernel === f, Object === f, File::Constants === f

x = ARGV.empty? ? File.stat("/") : nil
p IO === x, File === x, File::Stat === x, Mine === x, x.is_a?(IO), x.is_a?(File::Stat)
y = ARGV.empty? ? nil : File.stat("/")
p IO === y, File::Stat === y
s = File.stat("/")
p IO === s, File::Stat === s, Comparable === s
z = [File.stat("/"), $stdout, nil][ARGV.size]
p IO === z, File::Stat === z

t = Process.times
p t.is_a?(Sm), t.is_a?(Struct), t.is_a?(Mine)
# (and out of a slot that holds other values too, asked of a class value as well)
[t, nil, f, 1].each do |v|
  p [v.is_a?(Sm), v.is_a?(Struct), v.is_a?(Enumerable), v.is_a?(Mine), Sm === v, Struct === v, Process::Tms === v]
  p [Sm, Struct, Enumerable, Process::Tms, Object, Comparable].map { |k| k === v }
end
# (Enumerable, so a chain takes it: its members, not an empty list)
p Enumerator::Chain.new(t).to_a == [t.utime, t.stime, t.cutime, t.cstime]
p Enumerator::Chain.new([t, nil][ARGV.size], [1]).to_a.map(&:class)
begin
  Enumerator::Chain.new(5).to_a
rescue NoMethodError => e
  puts e.message
end
