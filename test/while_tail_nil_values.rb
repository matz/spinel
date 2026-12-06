# A while or until answers nil wherever its value is read, unless a
# `break v` leaves it with v: as a local's value, an element, a method's
# value beside an early `return` of an Integer, a Float, a String or an
# object (which stays nil-able), a ternary or case arm, a rescue's body,
# a block's value, a modifier loop's. infer-test checks that the nil-able
# returns keep their nil (sp_oint, sp_ofloat).
# a while/until in value positions, and methods ending in one whose value is read
def ends_while(n)
  k = 0
  while k < n
    k += 1
  end
end

def ends_until(n)
  k = 0
  until k >= n
    k += 1
  end
end

def ends_break(n)
  k = 0
  while k < n
    break k * 10 if k == 2
    k += 1
  end
end

def ends_bare_break(n)
  k = 0
  while true
    break if k >= n
    k += 1
  end
end

def ends_do_while(n)
  k = 0
  begin
    k += 1
  end while k < n
end

def ends_block_break(a)
  k = 0
  while k < 2
    a.each { |e| break e if e > 1 }
    k += 1
  end
end

def ret_or_while(n)
  return 5 if n > 3
  k = 0
  while k < n
    k += 1
  end
end

x = while false do end
p x
p(while false do end)
p [until true do end, 1]
p ends_while(3)
p ends_until(2)
p ends_break(5)
p ends_break(1)
p ends_bare_break(2)
p ends_do_while(3)
p ends_block_break([1, 2, 3])
p ret_or_while(4)
p ret_or_while(1)
y = ends_while(1)
p y.nil?
h = { a: ends_until(0) }
p h
z = ends_while(2) || "dflt"
p z
p "#{ends_while(1)}|"
v = [ends_break(5), ends_break(0)]
p v

def ret_or_nil(n)
  return 5 if n > 3
  k = n
  nil
end

def ret_or_while2(n)
  return 5 if n > 3
  k = 0
  while k < n
    k += 1
  end
end

def ret_or_until_f(n)
  return 2.5 if n > 3
  k = 0
  until k >= n
    k += 1
  end
end

def ret_s_or_while(n)
  return "s" if n > 3
  while false do end
end

p ret_or_nil(1), ret_or_nil(4)
p ret_or_while2(1), ret_or_while2(4)
p ret_or_until_f(1), ret_or_until_f(4)
p ret_s_or_while(1), ret_s_or_while(4)

class Pt
  attr_reader :x
  def initialize(x) = (@x = x)
end

def obj_or_while(n)
  return Pt.new(n) if n > 2
  k = 0
  while k < n
    k += 1
  end
end

def tern(n)
  n > 1 ? n * 3 : (while false do end)
end

def mod_while(n)
  k = 0
  k += 1 while k < n
end

def mod_until(n)
  k = 0
  k += 1 until k >= n
end

def inner_block_break(a)
  i = 0
  while i < 1
    a.each { |e| break e * 2 if e > 0 }
    i += 1
  end
end

def loop_in_case(n)
  case n
  when 1 then 7
  else
    while false do end
  end
end

def while_in_rescue(n)
  begin
    raise "x" if n > 5
    k = 0
    while k < n
      k += 1
    end
  rescue => e
    e.message
  end
end

def flt(n)
  return n * 0.5 if n > 2
  until true do end
end

o = obj_or_while(1)
p o
p obj_or_while(3).x
p tern(0), tern(2)
p mod_while(3), mod_until(2)
p inner_block_break([1, 2])
p loop_in_case(1), loop_in_case(2)
p while_in_rescue(2), while_in_rescue(9)
r = [1, 2].map { |x| k = 0; while k < x do k += 1 end }
p r
s = [3, 4].map { |x| x > 3 ? x : (while false do end) }
p s
p(mod_while(2) ? "t" : "f")
p(mod_while(1) || 42)
t = flt(1)
p t, flt(4)
q = flt(1).nil?
p q
w = 0
w += 1 until w > 3
p w
