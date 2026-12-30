# A `load` or `require` of the program's own on a receiver that may hold the Kernel module: Kernel's function takes a
# path only the run gives there, and stops the call of nothing else.
class Store
  def load(x) = [:store, x]
  def require(x) = [:needs, x]
end

def load_from(o, a) = o.load(a)
def require_from(o, a) = o.require(a)

p load_from(Store.new, "x"), load_from(Store.new, 5)
p require_from(Store.new, "x")
held = [Kernel, Store, 3]
begin
  load_from(held[2], "x")
rescue NoMethodError => e
  puts e.class
end
begin
  load_from(held[1], "x")
rescue NoMethodError => e
  puts e.class
end
begin
  load_from(held[0], "no such file")
rescue LoadError, NotImplementedError
  puts "not loaded"
end
def try_load(o, log)
  o.load((log << :path; "no such file"), (log << :wrap; true))
rescue LoadError, NotImplementedError
  log
end
p try_load(held[0], [])
