# NameError#receiver where the reflection's name is known only at run time (or
# is no instance variable's name): the object, or the class a method is not in.
class K
  def initialize = @a = 1
  def inspect = "k"
  def y = 1
  def get(n) = instance_variable_get(n)
end
class Plain
  def inspect = "plain"
end
class Bag
  def inspect = "bag"
  def put(n, v) = instance_variable_set(n, v)
end
S = Struct.new(:a)

def try
  p yield
rescue NameError => e
  p [e.class, e.message, e.name.to_s, e.receiver]
end

bad = ["bad"].first
no = ["@no"].first
k = K.new
try { k.instance_variable_get(bad) }
try { k.instance_variable_get("bad") }
try { K.new.instance_variable_get(:bad) }
try { k.get(bad) }
try { k.instance_variable_set(bad, 1) }
try { K.new.instance_variable_set("bad", 1) }
try { k.instance_variable_defined?(bad) }
try { k.instance_variable_defined?("bad") }
try { k.remove_instance_variable(bad) }
try { k.remove_instance_variable("bad") }
try { k.remove_instance_variable(no) }
try { k.remove_instance_variable(:@no) }
try { k.remove_instance_variable(["@a"].first) }
try { Plain.new.remove_instance_variable(:@no) }
bag = Bag.new
bag.put(["@z"].first, 3)
try { bag.remove_instance_variable(no) }
try { bag.remove_instance_variable(:@no) }
try { bag.remove_instance_variable(:@z) }
try { 3.instance_variable_get(bad) }
try { "s".instance_variable_get(bad) }
[K.new, Plain.new, Bag.new].each do |o|
  try { o.instance_variable_get(bad) }
  try { o.instance_variable_defined?(bad) }
  try { o.remove_instance_variable(no) }
  try { o.remove_instance_variable(:@no) }
end

nope = [:nope].first
try { k.method(nope) }
try { k.public_method(nope) }
try { K.method(nope) }
try { 3.method(nope) }
try { [K.new, 1].first.method(nope) }

s = S.new(1)
try { s[nope] }
try { s["nope"] }
try { s[nope] = 2 }
try { [s, 1].first[nope] }
try { s[[:a].first] }
