# A new Array a builtin answers, passed straight to a parameter that a
# caller also hands nil (or another kind) and that stores another kind,
# takes the stored element.
def tag(list)
  list << "end" if list
  list
end

def lg(s) = s

p tag([1, 2].map { |x| x * 10 })
p tag(Array.new(2, 0))
p tag(Array.new(2) { 0 })
p tag([0] * 2)
p tag((1..2).to_a)
p tag([2, 1].sort)
p tag([1, 2] + [3])
p tag([1, 2].dup)
p tag("1 2".split.map(&:to_i))
p tag([1.5, 2.5].map { |x| x * 2 })
p tag((lg(:b); Array.new(2, 0)))
p tag(ARGV.empty? ? [3].map { |x| x + 1 } : nil)
p tag(nil)

def sym(list)
  list.push(:z) unless list.is_a?(Integer)
  list
end
p sym(%w[a b].map(&:upcase))
p sym(7)

def st2(a)
  a[1] = "x" if a.is_a?(Array)
  a
end
p st2([5, 6].reverse)
st2({}) if ARGV.size > 99
