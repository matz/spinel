# A local that is nil until `||=` gives it an empty Array or Hash holds what is stored into it as any other does.

def case1
  h = nil
  c = [1]
  h ||= []
  h << c
  h[0] << "s"
  p c
end
case1

def case2
  h = nil
  c = [1]
  h = [] unless h
  h << c
  h[0] << "s"
  p c
end
case2

def go3(c)
  h = nil
  2.times { |i| h ||= []; h << c }
  h[0] << "s"
  h
end
def case3
  c = [1]
  p go3(c), c
end
case3

def case4
  h = nil
  c = [1]
  h ||= {}
  h[:a] = c
  h[:a] << "s"
  p c
end
case4

def case5
  h = nil
  c = "a"
  h ||= []
  h << c
  h[0] += "s"
  p h, c
end
case5

def case6
  h = nil
  h ||= []
  h << [1]
  x = h[0]
  x << 2.5
  p x, h
end
case6

def case7
  h = false
  h ||= []
  h << [1]
  h[0] << "s"
  p h
end
case7

def case8
  h = nil
  (h ||= []) << "a"
  h << "b"
  p h.join
  h << 3
  p h
end
case8

def go9(f)
  h = nil if f
  (h ||= {})[:a] = 1
  h[:b] = "x"
  h
end
def case9
  p go9(true), go9(false)
end
case9

def case10
  h = nil
  c = [1]
  (h ||= []).push(c)
  h.first << "s"
  p c
end
case10

def case11
  c = [1]
  d = [2]
  [c, d].each { |r| (h ||= []) << r; h[0] << "s" }
  p c, d
end
case11

def case12
  h = nil
  c = [1]
  (h ||= []) << c
  h[0] << "s"
  p c
end
case12

def case13
  h = nil
  h ||= []
  h << 1
  h << 2
  x = h[0] + h.sum
  p x, h
  h ||= {}
  p h.size
end
case13

def go14(n)
  buf = nil
  n.times do |i|
    buf ||= []
    buf << i * 2
  end
  buf
end
def case14
  p go14(3), go14(0)
  r = go14(2)
  p r.map { |x| x + 1 } if r
end
case14

def go15(ws)
  seen = nil
  ws.each { |w| (seen ||= {})[w] = true }
  seen ? seen.keys.sort : []
end
def case15
  p go15(%w[b a]), go15([])
end
case15

def go16(ws)
  cur = nil
  out = []
  ws.each do |w|
    if w == "|"
      out << cur if cur
      cur = nil
    else
      cur ||= []
      cur << w
    end
  end
  out << cur if cur
  out
end
def case16
  p go16(%w[a b | c | |]), go16([])
  go16(%w[a])[0] << 1
  r = go16(%w[a b])
  r[0] << 1
  p r
end
case16

def case17
  h = nil
  h &&= []
  p h
  h ||= []
  h.concat([[1]])
  h[0] << nil
  p h
end
case17
