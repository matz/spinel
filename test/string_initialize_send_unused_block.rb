s = +"abc"
p s.send(:initialize) { break 4 }
p s
s.send(:initialize, "q" * 2) { |*| break 9 }
p s
x = s.send(:initialize, "k") { 1 }
p x
class String
  def twice(o) = send(:initialize, o + o) { raise "no" }
end
t = +""
t.twice("ab")
p t

u = +"abc"
(nil; u).send(:initialize, "zz") { |*| break 9 }
p u
