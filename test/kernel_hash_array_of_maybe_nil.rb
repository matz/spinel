# Hash() and Array() of a variable that may be nil, whose class converts itself in several ways
def try(l)
  puts "#{l}: #{yield.inspect}"
rescue StandardError => e
  puts "#{l}: #{e.class}: #{e.message}"
end
class Bs; def to_hash = "s"; end
class Bi; def to_hash = 1; end
class Bn; def to_hash = nil; end
class Bh; def to_hash = { a: 1 }; end
class By; def to_hash = (yield if block_given?; "s"); end
class Bg; def to_hash = (yield if block_given?; { a: 1 }); end
def s(f)
  x = nil
  x = Bs.new if f
  Hash(x)
end
def i(f)
  x = nil
  x = Bi.new if f
  Hash(x)
end
def n(f)
  x = nil
  x = Bn.new if f
  Hash(x)
end
def h(f)
  x = nil
  x = Bh.new if f
  Hash(x)
end
def y(f)
  x = nil
  x = By.new if f
  Hash(x)
end
def g(f)
  x = nil
  x = Bg.new if f
  Hash(x)
end
[true, false].each do |f|
  try(:s) { s(f) }
  try(:i) { i(f) }
  try(:n) { n(f) }
  try(:h) { h(f) }
  try(:y) { y(f) }
  try(:g) { g(f) }
end
class As; def to_a = "s"; end
class Ai; def to_a = 1; end
class An; def to_a = nil; end
class Ah; def to_a = [1]; end
class Ay; def to_a = (yield if block_given?; "s"); end
class Ag; def to_a = (yield if block_given?; [1]); end
def as(f)
  x = nil
  x = As.new if f
  Array(x)
end
def ai(f)
  x = nil
  x = Ai.new if f
  Array(x)
end
def an(f)
  x = nil
  x = An.new if f
  Array(x)
end
def ah(f)
  x = nil
  x = Ah.new if f
  Array(x)
end
def ay(f)
  x = nil
  x = Ay.new if f
  Array(x)
end
def ag(f)
  x = nil
  x = Ag.new if f
  Array(x)
end
[true, false].each do |f|
  try(:as) { as(f) }
  try(:ai) { ai(f) }
  try(:an) { an(f).map(&:class) }
  try(:ah) { ah(f) }
  try(:ay) { ay(f) }
  try(:ag) { ag(f) }
end
class R2
  def initialize = @v = { b: 1 }
  def to_hash(x = 2) = @v.merge({ c: x })
end
class R3
  def initialize = @v = { b: 1 }
  def to_hash(x = 2) = (yield if block_given?; @v.merge({ c: x }))
end
def r2(f)
  x = nil
  x = R2.new if f
  Hash(x)
end
def r3(f)
  x = nil
  x = R3.new if f
  Hash(x)
end
p r2(true)
p r2(false)
p r3(true)
p r3(false)
class Df
  def initialize = @k = :z
  def to_hash(a = @k, b = a) = { a => b }
end
p Hash(Df.new)
