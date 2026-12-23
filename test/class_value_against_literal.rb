# A value typed as a Class compared with a literal of another kind: it is
# equal to none, in ==, != and `when`.
def equal(x)
  [x == 1, x == "a", x == :a, x == 1.5, x == true, x == [1], x == {}]
end

def unequal(x)
  [x != 1, 1 != x, "a" != x]
end

def pick(x)
  case x
  when nil then :nil
  when 1, "a", :b then :literal
  when true, false then :bool
  when /a/, [1] then :other
  else :class
  end
end

def chosen(x)
  case x
  when 2 then "two"
  when Class then "a class"
  end
end

[String, Integer].each do |k|
  p equal(k), unequal(k), pick(k), chosen(k), (k == 1 ? :eq : :ne)
end

# the operands still run
def count(x)
  seen = []
  r = x == [seen << 1]
  p r, seen.size
end
count(Float)

# a variable may hold nil, as a Class slot may: nil == nil
def same(k = nil)
  s = nil
  [k == s, (case k when s then 1 else 2 end)]
end
p same, same(String)
