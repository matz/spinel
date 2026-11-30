# read(nil) reads to the end, as read does, on a File or a StringIO held
# beside another kind and with a length that may be nil.
require "stringio"
s = StringIO.new("abc")
p s.read(nil)
n = nil
t = StringIO.new("de")
p t.read(n)
u = StringIO.new("fg")
u = 7 if ARGV.size > 99
p u.read(nil)
f = File.open(__FILE__)
f = 7 if ARGV.size > 99
p f.read(nil).size
f = File.open(__FILE__)
f = 7 if ARGV.size > 99
n = nil
n = 3 if ARGV.size > 99
p f.read(n).size
g = File.open(__FILE__)
g = 7 if ARGV.size > 99
p g.read(4)
p g.read(nil).size > 10
p g.read(nil)
p g.read(2)
