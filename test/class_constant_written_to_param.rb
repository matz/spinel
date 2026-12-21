# A parameter written a class constant only inside a block still holds
# what the caller or the iteration bound until that block runs.

def q(x)
  ARGV.each { x = Integer }
  x.to_s
end
p q(2)

def r(x)
  [].each { x = String }
  x + 1
end
p r(41)

p((1..5).count { |i| ARGV.each { i = Integer }; i.even? })

def s(k)
  [1].each { k = Array }
  k.new(2, 0)
end
p s(Hash)

def t(x = Integer)
  [].each { x = Float }
  x.name
end
p t
p t(String)
