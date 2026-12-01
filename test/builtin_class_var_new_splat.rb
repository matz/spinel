# A splat into `new` through a local that holds a builtin class:
# `k = Array; k.new(*args)` spreads the arguments as `Array.new(*args)`
# does, at each length, with CRuby's arity error past the last.

def local_array_new(*args)
  k = Array
  k.new(*args)
end

def local_top_array_new(*args)
  k = ::Array
  k.new(*args)
end

def copied_array_new(*args)
  k = Array
  r = k
  r.new(*args)
end

def local_hash_new(*args)
  k = Hash
  k.new(*args)
end

def local_string_new(*args)
  k = String
  k.new(*args)
end

def local_time_new(*args)
  k = Time
  k.new(*args)
end

p local_array_new(2, 0)
p local_array_new(3)
p local_array_new([1, 2])
p local_array_new
p local_top_array_new(2, :x)
p copied_array_new(1, "a")

h = local_hash_new(5)
p h[:missing]
p local_hash_new

p local_string_new("abc")
p local_string_new

t = local_time_new(2000, 1, 2, 3, 4, 5, "+00:00")
p [t.year, t.month, t.day, t.hour, t.min, t.sec]

begin
  local_array_new(1, 2, 3)
rescue ArgumentError => e
  p e.class, e.message
end

begin
  local_hash_new(1, 2)
rescue ArgumentError => e
  p e.class, e.message
end

begin
  local_string_new("a", "b")
rescue ArgumentError => e
  p e.class, e.message
end

begin
  local_array_new(-1)
rescue ArgumentError => e
  p e.class, e.message
end
