# Indexing a boxed or nilable String/Array subclass whose [] forwards to super
# with a Range (or other index forms) runs the proc-form clone with Range
# dispatch intact.

class Buf < String
  def [](*args)
    super
  end

  def slice(*args)
    super
  end
end

class BufBoxedOnly < String
  def [](*args)
    super
  end
end

class BufOneArg < String
  def [](arg)
    super
  end
end

class BufCopyRest < String
  def [](*args)
    r = args
    super(*r)
  end
end

class MyArr < Array
  def [](*args)
    super
  end
end

p Buf.new("foo")[0..1]
b = [Buf.new("foo"), nil].first
p b[0, 2]
p b[0..1]
p b[0...2]
p b[/oo/]
p b["oo"]
p b[0]
p b[-2, 2]
p b[10..12]
p b[0..1].class
p b.slice(0..1)
p b.slice(0, 2)

for x in [Buf.new("foo"), "foo"]
  p [x.class, x[0..1], x[0...2], x[/oo/], x["oo"], x[0], x[-2, 2], x[10..12]]
end

b2 = [BufBoxedOnly.new("abcdef"), nil].first
p [b2[1..3], b2[1...3], b2[/cd/], b2["cd"], b2[0], b2[10..12]]

b3 = [BufOneArg.new("abcdef"), nil].first
p [b3[1..3], b3[1...3], b3[/cd/], b3["cd"], b3[0], b3[10..12]]

b4 = [BufCopyRest.new("abcdef"), nil].first
p [b4[1..3], b4[1...3], b4[0, 2]]

p MyArr.new([1, 2, 3])[0..1]
a = [MyArr.new([1, 2, 3]), nil].first
p [a[0, 2], a[0..1], a[0...2], a[0], a[10..12]]
