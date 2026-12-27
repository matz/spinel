# Marshal's version header, its constants, the words for a builtin it has no
# record for and for a Struct class no constant names, and Data#with given
# a positional argument
def try
  r = yield
  puts r.inspect
rescue => e
  puts "#{e.class}: #{e.message.sub(/0x\h+/, "0x")}"
end

try { Marshal.load("bad") }
try { Marshal.load("\x04\x09i\x06") }
try { Marshal.load("\x05\x08i\x06") }
try { Marshal.load("\x04\x07i\x06") }
try { Marshal.load("\x04") }
try { [Marshal::MAJOR_VERSION, Marshal::MINOR_VERSION] }
try { Marshal.dump(proc {}) }
s = Struct.new(:a).new(1)
try { Marshal.dump(s) }
k = Struct.new(:b)
K2 = k
try { Marshal.load(Marshal.dump(k.new(3))) }

D = Data.define(:a, :b)
d = D.new(a: 1, b: 2)
try { d.with(1) }
try { d.with(1, a: 2) }
try { d.with(a: 5) }
try { d.with }
try { Data.define(:x).new(x: 1).with(2) }
