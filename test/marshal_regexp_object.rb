# Marshal of a Regexp and a bare Object.new, and its version constants
def e = (p yield) rescue p($!.class, $!.message)
e { Marshal.dump(/a/) }
e { Marshal.dump(/\A.\Z/im) }
e { Marshal.dump([/a/x, "s"]) }
r = /q/; e { Marshal.dump([r, r]) }
e { Marshal.dump(/é/) }
e { Marshal.dump(/\//) }
e { Marshal.dump(/a/n) }
e { Marshal.dump(/a/u) }
e { Marshal.load(Marshal.dump(/a(b)/i)) }
e { Marshal.load(Marshal.dump([r, r, /é/])) }
e { Marshal.load(Marshal.dump(/a(b)/i)).match("xAB")[1] }
o = Object.new
e { Marshal.dump(o) }
e { Marshal.dump([o, o, "a"]) }
e { Marshal.load(Marshal.dump(o)).class }
e { x = Marshal.load(Marshal.dump([o, o])); x[0].equal?(x[1]) }
e { [Marshal::MAJOR_VERSION, Marshal::MINOR_VERSION] }
e { Marshal.load("\x04\bo:\vObject\x00".b).class }
r = Marshal.load("\x04\b/\x06a\x00".b); p r, r.encoding, r.options
r = Marshal.load("\x04\bI/\x06a\x10\x06:\x06ET".b); p r, r.encoding, r.options
e { Marshal.load("\x04\b/\x06(\x00".b) }
e { Marshal.load("\x04\b/\x06".b) }
e { Marshal.load("\x04\b/\x06a".b) }
o = Object.new; o.instance_variable_set(:@a, [1, o]); o.instance_variable_set(:@b, "x")
e { Marshal.dump(o) }
z = Marshal.load(Marshal.dump(o)); p z.instance_variables, z.instance_variable_get(:@b), z.instance_variable_get(:@a)[1].equal?(z)
e { Marshal.dump(BasicObject.new) }
e { Marshal.dump(Marshal.load("\x04\bo:\x10BasicObject\x06:\a@xi\x06".b)) }
class Foo; attr_accessor :r, :o; end
f = Foo.new; f.r = /a+/m; f.o = Object.new
z = Marshal.load(Marshal.dump(f)); p z.r, z.o.class, z.r == f.r, "xaa" =~ z.r
p Marshal.load(Marshal.dump({ /k/ => :v, s: /z/ }))
p Marshal.load(Marshal.dump(/x#{1 + 1}/)).source
m = Marshal.load(Marshal.dump(/(?<y>\d+)/)).match("ab 12"); p m[:y], m.names
S = Struct.new(:re); p Marshal.load(Marshal.dump(S.new(/q/i)))
p Marshal::MAJOR_VERSION, Marshal::MINOR_VERSION.class, Marshal.const_get(:MAJOR_VERSION), defined?(Marshal::MINOR_VERSION)
sg = Object.new
def sg.hi = 1
begin; p Marshal.dump(sg); rescue => e; p e.class, e.message; end
2000.times { |i| Marshal.load(Marshal.dump([/a#{i}/, Object.new])) }
puts "ok"
# a container held by both kinds of object, the constants through a value, and cut records
class HoldList; attr_reader :held; def initialize(a) = @held = a; end
arr = [1, 2]
h = HoldList.new(arr); o = Object.new; o.instance_variable_set(:@x, arr)
x = Marshal.load(Marshal.dump([h, o]))
p x[0].held, x[1].instance_variable_get(:@x), x[0].held.equal?(x[1].instance_variable_get(:@x))
m = Marshal
p m::MAJOR_VERSION, m::MINOR_VERSION
["\x04\bI/\x06a\x00", "\x04\bI/\x06a\x00\x06i\x06T", "\x04\bI/\x06a\x00\x06"].each do |s|
  begin
    p Marshal.load(s.b)
  rescue ArgumentError => e
    p e.message
  end
end
p Marshal.load("\x04\bI/\x06a\x00\x06:\x06EF".b), Marshal.load("\x04\bI/\x06a\x10\x06:\x06ET".b).fixed_encoding?
["\x04\bo:\vObject\x06i\x06T", "\x04\bo:\x10BasicObject\x06i\x06T", "\x04\bo:\vObject\x06"].each do |s|
  begin
    Marshal.load(s.b)
  rescue ArgumentError => e
    p e.message
  end
end
