# A visibility word with a def, in parentheses as the arm of a ternary or
# a branch: the def is a conditional one, made with the word's visibility.
class Object
  ARGV.empty? ? (protected def pro = "p") : nil
  if ARGV.empty? then (private def pri = "q") end
  v = ARGV.empty? ? (def plain = "r") : nil
  p v
end
class K
  def e(o) = o.public_send(:pro)
  def f(o) = o.public_send(:pri)
end
p((K.new.e(3) rescue :nme))
p((K.new.f(3) rescue :nme))
p 4.plain
class J
  ARGV.empty? ? (protected def jp = 1) : nil
  r = ARGV.size > 9 ? (def jq = 2) : (def jr = 3)
  p r
end
p((J.new.jp rescue :nme), (J.new.jq rescue :nme), J.new.jr)
