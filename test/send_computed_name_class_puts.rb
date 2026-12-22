# A class method called by a name built at run time, in a top-level def that
# prints: `puts` and the like read self only where self is an IO, and the send
# was refused.
class Reg
  def self.f(*a) = a.size
  def self.g(*a) = a.first
end
def go(n) = puts(Reg.send("#{n}", -3))
def each_of(names) = names.each { |n| print Reg.send("#{n}", 4), "\n" }
def form(n) = printf("%d\n", Reg.send("#{n}", 5))
def pub(n) = puts(Reg.public_send("#{n}", 6))
go("f")
go("g")
each_of(%w[f g])
form("g")
pub("g")
begin
  go("h")
rescue NoMethodError => e
  puts e.message
end

# an IO answers its own puts, and the def runs from a class method too
def out(n) = puts($stdout.send("#{n}", "from send").inspect)
out("puts")
class Reg
  def self.say(n) = go(n)
end
Reg.say("g")
