# A call on a class held in a variable, with a block: each class the variable may hold yields what it yields, and
# the block's variables are of that kind there.
PATH = "class_value_block_kinds.txt"
File.write(PATH, "foo boo")

class Store
  def self.open(name, mode = "r")
    yield "store #{name}", mode
  end
  def self.glob(name) = yield([name])
end

def size_of(k, a) = k.open(a) { |f| f.to_s.size }
p size_of(Store, "x"), size_of(File, PATH) > 0

def content(k, a) = k.open(a) { |f| f.is_a?(File) ? f.read : f }
p content(Store, "x"), content(File, PATH)

def early(k, a) = k.open(a) { |f| next 3 if f.is_a?(String); 4 }
p early(Store, "x"), early(File, PATH)

def mode(k, a) = k.open(a) { |_f, m| m }
p mode(Store, "x"), mode(File, PATH)

# locals of the block, a nested block, and variables of the method around it
def count(k, a)
  n = 0
  seen = []
  k.open(a) do |f|
    t = f.is_a?(String) ? f : f.read
    seen << t
    t.each_char { |ch| n += 1 if ch == "o" }
  end
  [n, seen]
end
p count(Store, "x"), count(File, PATH)

def later(k, a)
  pr = nil
  k.open(a) { |f| s = f.to_s.size; pr = -> { s > 0 } }
  pr.call
end
p later(Store, "x"), later(File, PATH)

def each_found(k, a) = k.glob(a) { |x| p x }
each_found(Store, "z")
each_found(Dir, "class_value_block_kinds.t*")

# two builtins whose open yields different kinds
def path(k, a) = k.open(a) { |f| [f.path, f.class] }
p path(File, PATH), path(Dir, ".")

# an object of the program's beside a class
class Own
  def open(a) = yield(a)
end
def kind(k, a) = k.open(a) { |f| f.class }
p kind(Own.new, 1), kind(File, PATH)

File.delete(PATH)
