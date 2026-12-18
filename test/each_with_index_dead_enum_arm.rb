# spinel: gc-stress
# The block form of each_with_index splices only its block arm; the
# Enumerator arm it leaves out keeps no declared, rooted locals behind (its
# captured receiver cell and boxed yielder). Each shape below still answers
# as CRuby does: a typed walk, a block that keeps closures over its
# parameters, a String walk, the value of the call, the blockless form.

def weighted(a)
  s = 0.0
  a.each_with_index { |x, i| s += x * i }
  s
end

def closures(a)
  ps = []
  a.each_with_index { |x, i| ps << -> { x * 10 + i } }
  ps.map(&:call).sum
end

def labels(words)
  out = []
  words.each_with_index { |w, i| out << "#{w}#{i}" }
  out.join(",")
end

def answer(a)
  r = a.each_with_index { |x, i| x + i }
  r.length
end

def blockless(a)
  a.each_with_index.map { |x, i| x * i }.sum
end

3.times do
  puts weighted([1.5, 2.5, 4.0])
  puts closures([1, 2, 3])
  puts labels(%w[a b c])
  puts answer([7, 8, 9, 10])
  puts blockless([1, 2, 3])
  GC.start
end
