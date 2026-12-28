# A method the program defines on String runs for a String held with values
# of other classes, ahead of the builtin of its name.
class String
  def b = 1
  def scrub(*a) = [:scrub, a.size]
  def rstrip = size
  def scan(x) = x
  def include?(x) = [:inc, x]
  def key?(x) = [:key, x]
  def start_with?(*) = nil
  def concat(*a) = a.size
  def prepend(*a) = (self << "!"; 5)
  def to_sym = :mine
end

class Foo
  def b = 2
end

[+"q", Foo.new].each { |x| p x.b }
x = [+"abc", 1][0]
p x.scrub, x.scrub("a"), x.rstrip, x.scan("z"), x.start_with?("a"), x.to_sym
p x.concat("k"), x.prepend("k"), x
[+"q", ["a"], { "a" => 1 }].each { |y| p y.include?("a") }
[+"q", { "a" => 1 }].each { |y| p y.key?("a") }
begin
  [["a"], 1][0].key?("a")
rescue NoMethodError => e
  puts e.message
end

class Sub < String
  def b = 3
end
[Sub.new("s"), +"t", Foo.new].each { |y| p y.b }

# (an answer of another class than the builtin's own)
class String
  def hex(*a) = [self, :hex][1]
  def squeeze(*a) = [1, nil][1]
  def partition(*a) = [self, a.size][1]
  def split(*a) = [1, "split"][1]
end
z = [+"abc", 1][0]
p z.hex, z.squeeze, z.partition("b"), z.split("b")
