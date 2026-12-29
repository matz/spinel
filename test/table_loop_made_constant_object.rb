# A loop that sets constants to an object the block makes is not unrolled: each constant holds the object of
# the run, the same one where the block sets it twice, and frozen where it was frozen through another local.
def nm(s) = s + ""
module K
  NAMES = { 1 => "x", 2 => "y" }
  NAMES.each { |code, v|
    a = [code, code]
    const_set("A#{code}", a)
    const_set("B#{code}", a)
    s = "#{v}!"
    const_set("S#{code}", s)
    const_set("T#{code}", s)
    f = "#{v}?"
    t = f
    t.freeze
    const_set("F#{code}", f)
  }
end
%w[1 2].each do |i|
  a, b, s, t, f = %w[A B S T F].map { |l| K.const_get(nm(l + i)) }
  p a, a.equal?(b), s, s.equal?(t), s.frozen?, f, f.frozen?
end
# (the block changes the entry, and the name with it)
module M
  ["A" + "", "B" + ""].each { |n| n << "x"; const_set(n, 1) }
end
p M.constants.sort, M.const_get(nm("Ax"))
