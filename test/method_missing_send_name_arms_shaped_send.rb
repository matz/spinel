# A method_missing that forwards by its name keeps the names its callers hand
# it beside a send whose computed name can hand it none (`send("#{name}=", v)`
# on a self with no method_missing), and beside a class's own method_missing,
# whose super hands on the name it was given.
class Target
  def hello(x) = "hello #{x}"
  def add(a, b) = a + b
end
class Row
  attr_accessor :title, :size
  def assign(name, v) = send("#{name}=", v)
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args)
    @t.public_send(name, *args)
  end
  def respond_to_missing?(n, p = false) = true
end
class Macro
  def self.method_missing(name, *args)
    return super unless name.end_with?("_template")
    [name, args]
  end
  def self.respond_to_missing?(n, p = false) = true
end
t = [Target.new, Row.new][ARGV.size]
f = Fwd.new(t)
p f.hello(1)
p f.add(2, 3)
r = Row.new
r.assign("title", "t")
r.assign("size", 4)
p r.title, r.size
g = Fwd.new(r)
p g.title
g.size = 9
p r.size
p Macro.erb_template("x")
begin
  Macro.other(1)
rescue NoMethodError => e
  p e.class
end
begin
  f.missing_everywhere
rescue NoMethodError => e
  p e.class
end
