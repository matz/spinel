# spinel: gc-stress
# The default of an instance_exec block's parameter gives the variable its receiver was read from another object: self
# stays the first one, which nothing else holds then (SPINEL_GC_STRESS=2 frees it).
class C
  def initialize(v) = @v = v
end

def fill(i) = [i.to_s * 3, "y#{i}"].map { |s| s + "z" }
def made(i) = C.new([i, i.to_s])

def optional
  r = made(13)
  r.instance_exec(5) { |i, j = (r = made(2); fill(3); 6)| fill(i); p j, @v }
end
optional

def keyword
  r = made(14)
  r.instance_exec(5) { |i, j: (r = made(2); fill(3); 7)| fill(i); p j, @v }
end
keyword
