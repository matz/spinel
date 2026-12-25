# clone and dup of a subclass of a builtin class, of a Struct and of a Data.
class S < String
  def shout = upcase + "!"
  def self.mk = new("mk")
end
class A < Array; def two = 2; end
class H < Hash; def two = 2; end
class E < StandardError; def two = 2; def message = "m"; end
class E2 < E; def initialize(a) = (@a = a; super("zz#{a}")); attr_reader :a; end
class T < Time; def two = 2; end
class I < Set; def two = 2; end
class Mo < Module; def two = 2; end
class O < Object; def two = 2; end
St = Struct.new(:a) { def two = 2 }
class St2 < St; end
Da = Data.define(:a) { def two = 2 }
{ S => ["a"], A => [2, 0], H => [5], E => ["q"], E2 => [1], T => [2001], I => [[1]], Mo => [], O => [], St => [1], St2 => [3], Da => [1] }.each do |k, args|
  [:dup, :clone].each do |m|
    d = k.send(m)
    p [k, d.name, d.superclass, d.instance_methods(false).sort]
    o = d.new(*args)
    p [o.class.equal?(d), o.is_a?(k), o.is_a?(k.superclass)]
    p((o.two rescue o.shout))
    p o == k.new(*args)
  rescue => e
    puts "#{k}.#{m} #{e.class} #{e.message[0, 80]}"
  end
end
d = S.dup
p d.mk.class.equal?(d), d.new("x").dup.class.equal?(d), d.new("ab").shout, d.new("ab").inspect
x = Class.new(d) { def shout = super + "?" }
p x.new("q").shout
begin; raise E2.dup, 5; rescue E => e; p :no; rescue StandardError => e; p e.a, e.message; end
