# The facts after an if / elsif chain are the meet of every arm's: a local
# that one arm sets to nil is nil-able after the chain, wherever the arm
# is in the ladder, and so is one that an arm leaves unset.
def pick(k)
  v = 0
  if k == 0
    v = 10
  elsif k == 1
    v = 11
  elsif k == 2
    v = nil
  elsif k == 3
    v = 13
  else
    v = 14
  end
  v
end

def last_nil(k)
  v = 0
  if k == 0
    v = 1
  elsif k == 1
    v = 2
  else
    v = nil
  end
  v.nil? ? :nil : v + 1
end

def no_else(k)
  v = nil
  if k == 0
    v = 1
  elsif k == 1
    v = 2
  end
  v
end

def unless_else(k)
  v = 5
  unless k == 0
    v = nil
  else
    v = 6
  end
  v
end

def index_after(a, k)
  i = 0
  if k == 0
    i = 1
  elsif k == 1
    i = nil
  else
    i = 2
  end
  i ? a[i] : :none
end

p (0..4).map { |k| pick(k) }
p (0..2).map { |k| last_nil(k) }
p (0..2).map { |k| no_else(k) }
p (0..1).map { |k| unless_else(k) }
p (0..2).map { |k| index_after([7, 8, 9], k) }
p (0..4).map { |k| v = pick(k); v.nil? ? -1 : v + 1 }
