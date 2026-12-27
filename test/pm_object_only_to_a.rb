# frozen_string_literal: true
# Typed object with #to_a but no #deconstruct must not match an array pattern
# via sp_obj_to_a_fn, while Struct, Data, and Array subclasses still match,
# and qualifier === side effects still run before non-match.

class OnlyToA
  def to_a
    puts "OnlyToA#to_a!"
    [1]
  end
end

class Qual
  def self.===(other)
    puts "Qual#=== called"
    true
  end
end

class MyArray < Array
end

P = Struct.new(:x)
D = Data.define(:x)

def chk_only(x)
  case x
  in [1] | 2
    puts "only: matched"
  else
    puts "only: no match"
  end
  case x
  in Qual[1] | 2
    puts "qual: matched"
  else
    puts "qual: no match"
  end
end

def chk_myarr(x)
  case x
  in [1] | 2
    puts "myarr: matched"
  else
    puts "myarr: no match"
  end
end

def chk_struct(x)
  case x
  in [1] | 2
    puts "struct: matched"
  else
    puts "struct: no match"
  end
end

def chk_data(x)
  case x
  in [1] | 2
    puts "data: matched"
  else
    puts "data: no match"
  end
end

a = [OnlyToA.new, 1]
puts [*a[0]].inspect
chk_only(OnlyToA.new)
ma = MyArray.new
ma << 1
chk_myarr(ma)
chk_struct(P.new(1))
chk_data(D.new(1))

# Base < String / Base < Hash without #deconstruct holding a Derived descendant with #deconstruct
class StrBase < String
end

class StrDec < StrBase
  def deconstruct
    [self.to_s, 1]
  end
end

class HashBase < Hash
end

class HashDec < HashBase
  def deconstruct
    [:hd, size]
  end
end

def chk_strbase(x)
  case x
  in [a, b]
    puts "strbase: #{a},#{b}"
  else
    puts "strbase: no match"
  end
  case x
  in StrBase[a, b]
    puts "strbase_q: #{a},#{b}"
  else
    puts "strbase_q: no match"
  end
end

def chk_hashbase(x)
  case x
  in [a, b]
    puts "hashbase: #{a},#{b}"
  else
    puts "hashbase: no match"
  end
end

chk_strbase(StrBase.new("plain"))
chk_strbase(StrDec.new("dec"))
hb = HashBase.new
hb[:k] = 1
hd = HashDec.new
hd[:k] = 1
chk_hashbase(hb)
chk_hashbase(hd)
