# A table's row reached through a second name is the row itself: a nil pushed
# there, or a map! on `row || []`, once went to a widened copy and was lost.
def push_nil
  t = [[2, 1], [3]]
  x = t[0]
  x << nil
  p t, t[0]
end

def push_nil_float
  t = [[2.5], [3.5]]
  x = t.last
  x.push(1.5, nil)
  p t
end

def push_nil_walk
  t = [[2, 1], [3]]
  i = 0
  while i < t.size
    x = t[i]
    x << nil
    i += 1
  end
  p t
end

def map_or
  t = [[2, 1], [3]]
  t.each { |r| x = r || []; x.map! { |n| n + 1 } }
  p t
end

def collect_or
  t = [[2.5, 1.5], [3.5]]
  t.each { |r| x = r || []; x.collect! { |n| n * 2 } }
  p t
end

push_nil
push_nil_float
push_nil_walk
map_or
collect_or
