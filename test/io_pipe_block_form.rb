# IO.pipe with a block: CRuby yields the pair as one Array, which `|r, w|`
# splats, closes both ends when the block ends, and answers the block's
# value. The block may be literal, a forwarded Proc, lambda or Method, a
# Symbol, or a block argument that is nil (the blockless form, the pair).
# It closes the ends it opened, whatever the block puts in the Array.
def roundtrip(text)
  IO.pipe do |r, w|
    w.write(text)
    w.close
    r.read
  end
end
p roundtrip("abc")

ends = nil
v = IO.pipe { |r, w| ends = [r, w]; w.puts("x"); :done }
p v, ends.map(&:closed?)

pr = proc { |r, w| w.write("pr"); w.close; r.read }
p IO.pipe(&pr)
lam = ->(pair) { pair.map(&:class) }
p IO.pipe(&lam)

def reader(pair) = pair.size
p IO.pipe(&method(:reader))
p IO.pipe(&:size)

def fwd(&b) = IO.pipe(&b)
p fwd { |r, w| w.close; r.read }
pair = fwd
p pair.map(&:class)
pair.each(&:close)

r = IO.pipe do |rd, wr|
  break :broke if true
  :not_reached
end
p r

begin
  IO.pipe { |rd, wr| ends = [rd, wr]; raise "boom" }
rescue => e
  p e.message, ends.map(&:closed?)
end

p [IO.pipe { |rd, wr| wr.close; rd.read }, IO.pipe(&pr)]

# the ends it opened are closed whatever the block puts in the Array
r0 = nil
IO.pipe { |a| r0 = a[0]; a[0] = nil; a[1] = nil }
p r0.closed?
