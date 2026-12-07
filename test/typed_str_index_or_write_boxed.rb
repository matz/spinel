# spinel: not-cruby
# spinel: needs-rbs-parser
# Typed String container ||= stores with boxed values preserve String handle
# identity, store nil as nil, and raise TypeError for non-String values.

# @rbs (Array[String], untyped) -> void
def fill_arr_stmt(a, v)
  a[1] ||= v
end

# @rbs (Array[String], untyped) -> String?
def fill_arr_expr(a, v)
  a[1] ||= v
end

# @rbs (Hash[String, String], untyped) -> String?
def fill_hash_expr(h, v)
  h["k"] ||= v
end

s = +"hi"
a = [+"a"]
fill_arr_stmt(a, s)
p [a[1], a[1].equal?(s)]
s << "!"
p a

b = [+"a"]
fill_arr_stmt(b, nil)
p b

c = [+"a"]
begin
  fill_arr_stmt(c, 42)
  p [:unexpected, c]
rescue TypeError
  p :arr_stmt_type_error
end

d = [+"a"]
s2 = +"ok"
r = fill_arr_expr(d, s2)
p [r, d[1].equal?(s2)]

e = [+"a"]
begin
  fill_arr_expr(e, 42)
  p [:unexpected, e]
rescue TypeError
  p :arr_expr_type_error
end

h1 = { "a" => +"x" }
s3 = +"val"
rh = fill_hash_expr(h1, s3)
p [rh, h1["k"].equal?(s3)]
s3 << "!"
p h1["k"]

h2 = { "a" => +"x" }
begin
  fill_hash_expr(h2, 42)
  p [:unexpected, h2]
rescue TypeError
  p :hash_expr_type_error
end
