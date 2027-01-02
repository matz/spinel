# A String row reached through a second name: what is stored there is seen
# in the table, whether it is a String or widens the row.
def same(q) = q

def push_float
  t = [["a", "b"], ["c"]]
  t.each { |r| x = r || []; x << 1.5 }
  p t
end

def ivar_index
  t = [["a", "b"], ["c"]]
  t.each { |r| @x = r; x = @x; x[0] = 0.5 }
  p t
end

def fill_float
  t = [["a", "b"], ["c"]]
  t.each { |r| x = r || []; x.fill { |i| i * 0.5 } }
  p t
end

def map_strings
  t = [["a", "b"], ["c"]]
  t.each { |r| x = r || []; x.map! { |s| s.upcase } }
  p t
end

def push_nil
  t = [["a", "b"], ["c"]]
  x = t[0]
  x << nil
  p t
end

def push_strings
  t = [["a", "b"], ["c"]]
  t.each { |r| x = same(r); x << "z"; x.unshift("y#{x.size}") }
  p t, t.map { |r| r.join("-") }
end

def empty_rows
  t = [[], ["a"], []]
  t[0] << "k"
  t[2] << "m" << "n"
  p t, t.map(&:size)
  u = []
  u << []
  u[0] << "s"
  u << [1, 2]
  p u
end

push_float
ivar_index
fill_float
map_strings
push_nil
push_strings
empty_rows

# A split row can take an Integer, both through the walk and by index.
def change_in_walk
  rs = ["x:3", "y:4"].map { |s| s.split(":") }
  rs.each { |r| r[1] = r[1].to_i }
  p rs
end
def direct_store
  rs = ["x:3", "y:4"].map { |s| s.split(":") }
  rs[0][1] = 7
  p rs
end
change_in_walk
direct_store

# The block can return either an Integer or the String it received.
def mixed_map
  rs = ["a:b"].map { |line| line.split(":") }
  rs.each { |r| r.map! { |s| s == "a" ? 1 : s } }
  p rs
end

def mixed_collect
  rs = ["a:b"].map { |line| line.split(":") }
  rs.each { |r| r.collect! { |s| s == "b" ? 2 : s } }
  p rs
end

mixed_map
mixed_collect

def mixed_store
  rs = ["a:b"].map { |line| line.split(":") }
  rs.each { |r| r[1] = r[0] == "a" ? 1 : r[1] }
  p rs
end

mixed_store

def generated_rows
  rs = Array.new(2) do |i|
    next "a:b".split(":") if i == 0
    "c:a".split(":")
  end
  rs.each { |r| r.map! { |s| s == "a" ? 1 : s } }
  p rs
end

generated_rows

def optional_rows
  a = Array.new(2) { |i| i == 0 ? "a:b".split(":") : nil }
  a.each { |r| r.map! { |s| s == "a" ? 1 : s } if r }
  p a

  b = Array.new(2) do |i|
    next "a:b".split(":") if i == 0
    nil
  end
  b.each { |r| r.map! { |s| s == "a" ? 1 : s } if r }
  p b

  c = Array.new(2) { |i| "a:b".split(":") if i == 0 }
  c.each { |r| r.map! { |s| s == "a" ? 1 : s } if r }
  p c
end

optional_rows

def conditional_rows
  a = Array.new(2) { |i| i == 0 ? "a:b".split(":") : "c:a".split(":") }
  a.each { |r| r.map! { |s| s == "a" ? 1 : s } }
  p a

  b = Array.new(2) do |i|
    next (i == 0 ? "a:b".split(":") : "c:a".split(":"))
  end
  b.each { |r| r.map! { |s| s == "a" ? 1 : s } }
  p b
end

conditional_rows
