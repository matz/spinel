def one
  "in" =~ /i/
  yield
end
def two(v)
  "in" =~ /n/
  r = yield v
  [r, $~ && $~[0]]
end
def a
  "xab" =~ /a/
  one { |x = $~[0]| x }
end
def b
  "xab" =~ /a/
  one { |x = ("zq" =~ /q/)| x }
  $~[0]
end
def c
  "xab" =~ /b/
  one { |k: $~[0]| k }
end
def d
  "xab" =~ /b/
  two(1) { |v, x = ("zq" =~ /q/)| x }
end
def e
  "xab" =~ /b/
  two(1) { |v, x = ("zq" =~ /q/)| x }
  $~[0]
end
def f
  "xab" =~ /b/
  one { |x = $&| x }
end
def g
  "xab" =~ /a(b)/
  one { |x = $1| x }
end
def h
  "xab" =~ /a/
  pr = one { |x = proc { $~[0] }| x }
  pr.call
end
def i
  "xab" =~ /a/
  one { |x = $~[0]| $~ ? x : nil }
end
%i[a b c d e f g h i].each do |m|
  r = begin
    case m
    when :a then a
    when :b then b
    when :c then c
    when :d then d
    when :e then e
    when :f then f
    when :g then g
    when :h then h
    else i
    end
  rescue NoMethodError => ex
    ex.message
  end
  p [m, r]
end

# the yielded values read the yielding method's registers, whatever the block binds
def y1
  "mn" =~ /(m)(n)/
  yield $1
  yield $1, $2
  yield "v#{$1}"
  yield a: $1
  yield [$1, $~[0]]
  yield({ k: $2 })
  yield Regexp.last_match(1)
  yield $&
  yield(*[$1, $2])
  2.times { yield $1 }
end
def k1
  "xab" =~ /(x)/
  y1 { |x, &blk| p [x, blk.class] }
  y1 { |x = $~[0], y = $1| p [x, y] }
  y1 { |x, &blk| p [x, $1, blk.nil?] }
  p $1
end
k1
def y2
  "gh".gsub(/(g)/) { yield $1; "" }
  "ij".scan(/(j)/) { yield $1 }
  "st" =~ /(t)/
  i = 0
  while i < 2
    yield $1, i
    i += 1
  end
end
def k2
  "xab" =~ /(b)/
  y2 { |v, w = $1, &blk| p [v, w, blk.class] }
end
k2
def y3
  "cd" =~ /(c)/
  yield(("ef" =~ /(f)/), $1)
  yield $1, ("gh" =~ /(h)/), $1
  r = ("kl" =~ /(l)/) && yield($1)
  p r
  [("op" =~ /(p)/), yield($1)]
end
def k3
  "xab" =~ /(a)/
  p y3 { |*v, &blk| v }
  y3 { |x, y, z, &blk| p [x, y, z] }
end
k3

# a splat's elements and a `**`'s pairs are taken ahead of a later value that changes them
def s1
  "uv" =~ /(u)/
  a = [1, 2]
  yield(*a, (a.pop; $1))
  b = [1, 2]
  yield(b, (b = nil; $1))
  h = { k: 1 }
  yield(**h, j: (h[:z] = 2; $1))
  o = { "s" => 1 }
  yield(**o, j: (o["z"] = 2; $1))
  s = +"a"
  yield("v#{s}", (s << "x"; $1))
  c = [1]
  yield(*c, $1, (c << 3; 4))
end
# ...and where no value reads the registers, each runs where the block's parameters bind it
def s2
  h = { k: 1 }
  yield(**h, j: (h[:z] = 2; 0))
  s = +"a"
  yield("v#{s}", (s << "x"; 0))
  a = [1, 2]
  yield(*a, (a.pop; 0))
end
def k4
  "xab" =~ /(x)/
  s1 { |*v, &blk| p v, blk.nil? }
  s1 { |x = $~[0], *v| p [x, v] }
  s1 { |*v| p [v, $1] }
  s1 { |*v, **kw| p [v, kw, $~[0]] }
  s2 { |*v, &blk| p v, blk.nil? }
  s2 { |x = $~[0], *v| p [x, v] }
  s2 { |*v| p [v, $1] }
  p $1
end
k4

# ...a `**` of a Hash not typed as one, and of each typed Hash
def s3(x)
  "uv" =~ /(u)/
  h = x ? { k: 1 } : nil
  yield(**h, j: (h = nil; $1))
  a = { "s" => "t" }
  yield(**a, j: (a["z"] = "w"; $1))
  b = { "s" => 1, 2 => :c }
  yield(**b, j: (b.clear; $1))
  p h, a, b
end
def k5
  "xab" =~ /(x)/
  s3(true) { |**o, &blk| p o, blk.nil? }
  s3(true) { |x = $~[0], **o| p [x, o] }
  s3(true) { |**o| p o, $1 }
end
k5

# a proc whose parameter default alone reads the registers reads its maker's when called
def mk
  "aa" =~ /(a)/
  [proc { |x = $~| x && x[0] }, proc { |x = $1| x }, lambda { |k: $&| k }, ->(x = $~) { x && x[0] },
   proc { |x = ("in" =~ /(i)/)| $1 }, proc { |x = 1| x }]
end
def use(list)
  "zz" =~ /(z)/
  list.each { |pr| p pr.call }
  p $~[0]
end
use(mk)

# a boxed `**` that is no Hash keeps the bind's TypeError
def s4(x)
  "uv" =~ /(u)/
  n = 0
  yield(**x, j: (n += 1; $1))
rescue TypeError => e
  p e.message
end
def k6
  "xab" =~ /(x)/
  [Integer, Comparable, 1, "s", nil, { a: 1 }].each do |v|
    s4(v) { |**o, &blk| p o, blk.nil? }
  end
end
k6
