# A String Array constant of a class, read by a literal const_get and
# directly: the const_get makes the constant the general Array, and its
# readers take that type too, as CRuby reads one Array.
class B
  M = ["p", "q"]
end
class C < B; end

p B.const_get(:M)
B::M.each { |s| puts s }
p C.const_get(:M)
B::M.each_with_index { |s, i| puts "#{i} #{s}" }

class D
  L = ["x"]
end
p D.const_get(:L, false)
p D.const_get(ARGV[0] || "L")
p D::L.map(&:upcase)
