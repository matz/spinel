# A boxed builtin receiver (e.g. Random) whose builtin arity guard raises
# ArgumentError while a reopened Object method of the same name returns a
# non-poly typed value (e.g. IntArray or String) must preserve the raise
# expression's outer slot type rather than boxing it as the face's natural type.

class Random
end

class Object
  def rand(a, b) = [a, b]
  def bytes(a, b) = "#{a}:#{b}"
end

# 1. Random receiver with 2 args -> ArgumentError after evaluating args in order
r = [Random.new(1), nil][0]
k = 5
res = begin
  r.rand(k, (k = 7; 1)).class
rescue ArgumentError => e
  [:arg_err, k, e.message]
end
p [:random_rand_2args, res]

# 2. nil receiver with 2 args -> Object#rand(a, b) returns IntArray
n = [Random.new(1), nil][1]
k2 = 10
p [:nil_rand_2args, n.rand(k2, (k2 = 20; 3)), k2]

# 3. Random receiver with valid 1 arg -> Random#rand(10) still returns Integer
p [:random_rand_1arg, r.rand(10).is_a?(Integer)]

# 4. Random#bytes with 2 args beside Object#bytes returning String
res_b = begin
  r.bytes(1, 2)
rescue ArgumentError => e
  [:bytes_err, e.message]
end
p [:random_bytes_2args, res_b]
p [:nil_bytes_2args, n.bytes(3, 4)]
p [:random_bytes_1arg, r.bytes(4).bytesize]
