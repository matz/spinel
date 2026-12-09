# A constant a multiple assignment writes is its class's own, whatever
# another class calls one of its constants.
class Plain
  LIT = :plain
  POST = :plain
  REST = :plain
  DEEP = :plain
  PAIR = :plain
  ONE = :plain
  RD = :plain
  EMPTY = :plain
  ARY = :plain
  def self.all = [LIT, POST, REST, DEEP, PAIR, ONE, RD, EMPTY, ARY]
end

def pair_of(n) = [n.to_s, n]

class Multi
  LIT, LIT2 = "lit", 2
  *HEAD, POST = 1, 2, "post"
  FIRST, *REST = "a", "b", "c"
  (DEEP, DEEP2), DEEP3 = ["deep", 1.5], 3
  PAIR, PAIR2 = pair_of(7)
  ONE, EMPTY = 1
  ARY, ARY2 = %w[x yy].map(&:size)
  RD, WR = IO.pipe
  def lit = LIT + LIT2.to_s
  def self.close
    WR.puts "piped"
    WR.close
    line = RD.gets
    RD.close
    line
  end
end

class Both
  LIT, LIT2 = 10, "two"
  def lit = LIT + 1
end

p Plain.all
p Multi::LIT, Multi::LIT2, Multi.new.lit
p Multi::HEAD, Multi::POST
p Multi::FIRST, Multi::REST
p Multi::DEEP, Multi::DEEP2, Multi::DEEP3
p Multi::PAIR, Multi::PAIR2
p Multi::ONE, Multi::EMPTY
p Multi::ARY, Multi::ARY2
p Multi.close
p Both::LIT, Both::LIT2, Both.new.lit

# a top-level constant of the name keeps its own value and type
TOP = 5
module Inner
  TOP, SIDE = "inner", nil
  def self.top = TOP + "!"
end
p TOP + 1, Inner.top, Inner::SIDE
