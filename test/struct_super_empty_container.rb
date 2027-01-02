# An empty Hash or Array that an initialize hands super is built at the kind the methods store into the member
class S1 < Struct.new(:m)
  def initialize = super({})
  def put = m[:a] = 1
end
s = S1.new
s.put
p s.m, S1.new.m
class S2 < Struct.new(:m, :n)
  def initialize(x) = super({}, [])
  def put(x) = m[x] = 1
  def add(x) = n << x
end
s = S2.new(3)
s.put(4)
s.add("q")
p s
class S3 < Struct.new(:m, :n)
  def initialize = super({}, [])
  def put = m[1.5] = :x
  def add = n << 1.5
end
s = S3.new
s.put
s.add
p s
class D4 < Data.define(:m)
  def initialize(m: nil) = super(m: {})
  def put = m[:a] = "s"
end
d = D4.new
d.put
p d
class S5 < Struct.new(:m, :k, keyword_init: true)
  def initialize(k:) = super(m: {}, k: k)
  def put = m[k] = [1]
end
s = S5.new(k: :z)
s.put
p s
class S6 < Struct.new(:m)
  def initialize = super(Hash.new)
  def put = m[:a] = 1
end
s = S6.new
s.put
p s.m
class T6 < Struct.new(:m)
  def initialize = super(Hash.new(0))
  def put(k) = m[k] += 1
end
t = T6.new
t.put(:b)
p t.m
