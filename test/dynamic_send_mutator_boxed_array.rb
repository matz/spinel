# A mutator reached through a send by a run-time name, on a receiver that
# may be an Array of Integers or a String, stores what CRuby stores: the
# Array is built to hold any value, and a forwarded block no caller fills
# is no block, even beside a class with a method_missing
class W
  def initialize(a) = @a = a
  def method_missing(n, *args, &b) = @a.__send__(n, *args, &b)
end

def s(o, m, *a, &b) = o.__send__(m, *a, &b)
def t(o, m, *a) = o.__send__(m, *a)
def u(o, m, i, v, &b) = o.__send__(m, i, v, &b)

k = ARGV.size
p s([[1, 2, 3], +"abc"][k], :insert, 1, "q")
p s([+"abc", [1, 2, 3]][k], :insert, 1, "q")
p t([[1, 2, 3], +"abc"][k], :insert, 1, "q")
p t([[1, 2, 3], +"abc"][k], :push, "q", 4.5)
p t([[1, 2, 3], +"abc"][k], :unshift, :z)
p u([[1, 2, 3], +"abc"][k], :insert, 1, "q")
p s([[1, "a"], +"abc"][k], :insert, -1, "q", "r")
p s([[1, 2], +"abc"][k], :concat, ["x"])
p s([[1, 2], +"abc"][k], :length)
p W.new([1, 2]).size

# a `&b` given to insert on a boxed receiver: an object converts by its
# to_proc first; a block parameter the method writes another value into
# raises TypeError
class InsTp
  def to_proc
    puts "to_proc"
    proc { 0 }
  end
end
ins_b = InsTp.new
ins_x = [[1, 2], "ab"][ARGV.size]
p ins_x.insert(1, 9, &ins_b)
def ins_reb(o, &b)
  b = 5 if o.size > 1
  o.insert(1, 6, &b)
end
begin
  p ins_reb(ins_x)
rescue TypeError => e
  p e.class
end
ins_n = 5
begin
  ins_x.insert(1, 4, &ins_n)
  p :stored
rescue StandardError
  p :raised
end
p ins_x
