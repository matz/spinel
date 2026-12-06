# p, pp and inspect run a program's own String#inspect, also for a String
# held in an Array, a Hash, a Struct or an object, or boxed.
class String
  alias_method :plain_inspect, :inspect
  def inspect
    "S" + plain_inspect
  end
end
class Foo
  def initialize
    @s = "iv"
    @n = 1
  end
end
P = Struct.new(:name, :n)
p "abc"
p ["a", "b"]
p({ "k" => "v", s: "t" })
p P.new("st", 2)
puts Foo.new.inspect.sub(/0x\h+/, "XX")
pp "pp"
pp ["x"]
puts "abc".inspect
puts ["q", :r, nil, 1.5].inspect
x = ["s", 1, nil][ARGV.size]
p x
p x.inspect
p :sym, nil, 1
s = +"mut"
s << "able"
p s
puts "#{"plain"}"
puts ["e"].to_s
p "a\nb"
z = nil
z = "late" if ARGV.empty?
p z
def show(v) = p(v)
show("poly")
show(3)
p "a", "b"
r = p("ret")
puts r
