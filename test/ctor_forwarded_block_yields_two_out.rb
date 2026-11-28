# A block handed on to new through a method's &b keeps the yield target it
# was given, so a yield in it reaches the block two or more splices out.

class W
  def initialize(&b) = (@r = yield)
  attr_reader :r
end

def mk(&b) = W.new(&b).r
def mk2(&b) = mk(&b)

def outer2 = mk { yield + 1 }
def outer3 = outer2 { yield * 2 }
p outer3 { 5 }

def deep2 = mk2 { yield + 10 }
def deep3 = deep2 { yield * 3 }
p deep3 { 1 }

p [outer3 { 1 }, outer3 { 2 }]
p(outer3 { break :out })
p(outer3 { next 7 })

def fo(&b) = mk(&b)
def via = fo { yield.to_s }
def via2 = via { yield + 1 }
p via2 { 41 }
