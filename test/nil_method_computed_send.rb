# A send of a computed name, which a reopened NilClass has too, on the value
# that is there and on nil. The method has an optional parameter or another
# result type than the builtin of the name.
class NilClass
  def succ = :nil_succ
  def empty? = :nil_empty
  def index(a = 1) = ["q", a]
  def divmod(a = 1) = "n#{a}"
end

def int(i) = i > 0 ? 3 : nil
def float(i) = i > 0 ? 7.5 : nil
def text(i) = i > 0 ? "xy" : nil

name = [:succ, :to_s][ARGV.size]
p int(1).send(name), int(0).send(name)
name = [:empty?, :to_s][ARGV.size]
p text(1).send(name), text(0).send(name)
name = [:index, :to_s][ARGV.size]
p text(1).send(name, "y"), text(0).send(name, "y")
name = [:divmod, :to_s][ARGV.size]
p float(1).send(name, 2), float(0).send(name, 2)
begin
  float(1).send(name, "y")
rescue => e
  p e.class, e.message
end
