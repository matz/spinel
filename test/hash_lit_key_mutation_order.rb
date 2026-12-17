# Hash literals evaluate all contiguous assoc keys and values before inserting
# (flushed ahead of `**` splats). An in-place mutation of a String key by a
# later pair must be observed at insertion time, while rebinding the variable
# must not change the already-evaluated key object.

def change(s, to = "b")
  s.replace(to)
  2
end

def make_str_int(s)
  { s => 1, "z" => change(s) }
end

def make_str_str(s)
  { s => "v1", "z" => (s.replace("b"); "v2") }
end

def make_str_poly(s)
  { s => 1, "z" => (s.replace("b"); "two") }
end

def make_poly_poly(s)
  { s => 1, 99 => change(s) }
end

def make_rebind(s)
  { s => 1, "z" => (s = "other".dup; 2) }
end

def make_overwrite(s)
  { s => 1, "b" => change(s) }
end

def make_same_key(s)
  { s => 1, s => change(s) }
end

def make_later_key_mutates(s)
  { s => 1, change(s).to_s => 3 }
end

def make_splat_boundary(s)
  { s => 1, **({ "z" => change(s) }) }
end

def make_expr_key(a)
  { a[0] => 1, "z" => (a[0].replace("b"); 2) }
end

def make_grow_key(s)
  { s => 1, "z" => (s.replace("b" * 100); 2) }
end

def make_immut_prefix_poly(s)
  { 1 => "a", s => 2, "z" => change(s) }
end

def put_standalone(h, s)
  h[s] = 1
  change(s)
  h
end

p make_str_int("a".dup)
p make_str_str("a".dup)
p make_str_poly("a".dup)
p make_poly_poly("a".dup)
p make_rebind("a".dup)
p make_overwrite("a".dup)
p make_same_key("a".dup)
p make_later_key_mutates("a".dup)
p make_splat_boundary("a".dup)
p make_expr_key(["a".dup])
p make_grow_key("a".dup)
p make_immut_prefix_poly("a".dup)
p put_standalone({ "z" => 2 }, "a".dup)
