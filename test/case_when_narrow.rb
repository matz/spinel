# `case v` on a poly local: each `when K` arm runs only where `K === v`
# held, so v's reads in it are narrowed to K (as an `if v.is_a?(K)` arm's
# are) -- a method only K defines binds statically there. A `when` naming
# classes of different types, an arm that writes v, a read inside a block,
# and a class whose `===` the program defines keep v boxed.
class Point
  def initialize(x) = @x = x
  def norm = @x.abs
end

class Picky
  def self.===(other) = other == 42
  def picky = "picky"
end

def show(v)
  case v
  when String then v.upcase + "!"
  when Float then (v.round(1) * 2).to_s
  when Symbol then v.length.to_s
  when Point then "point #{v.norm}"
  else "other #{v.inspect}"
  end
end

def mixed(v)
  case v
  when String, Symbol then "text #{v.to_s.size}"
  when Float
    v = v.to_i
    "rewritten #{v}"
  else "other"
  end
end

def in_block(v)
  case v
  when String then [1, 2].map { |i| v * i }.join(",")
  else "no"
  end
end

def picky(v)
  case v
  when Picky then "matched #{v.inspect}"
  else "not #{v.inspect}"
  end
end

[ "abc", 1.25, :sym, Point.new(-3), nil, 7 ].each { |v| puts show(v) }
[ "ab", :cd, 2.75, nil ].each { |v| puts mixed(v) }
[ "x", 3 ].each { |v| puts in_block(v) }
[ 42, Picky.new, "s" ].each { |v| puts picky(v).sub(/0x\h+/, "0x") }

# a lambda or block that writes v can run inside the arm, after the test:
# v keeps its box there, in a `when` arm and an is_a? arm alike
def via_case(v)
  set = -> { v = 1.5 }
  case v
  when String
    set.call
    v.class.to_s
  else "else"
  end
end

def via_isa(v)
  set = -> { v = 2.5 }
  if v.is_a?(String)
    set.call
    v.class.to_s
  else "else"
  end
end

def via_block(v)
  case v
  when String
    [1].each { v = :changed }
    v.class.to_s
  else "else"
  end
end

p via_case("a"), via_case(:s)
p via_isa("a"), via_isa(:s)
p via_block("a"), via_block(1.0)
