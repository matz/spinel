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
