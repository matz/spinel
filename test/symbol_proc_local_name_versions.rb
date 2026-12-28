# `&s` of a local whose stores are Symbols the program spells reaches the
# methods of those names, so each call there meets the version of its time.
class A
  def v = 1
  def w = v
  def x = v + 10
end
a = A.new
s = :w
c = ARGV.empty? ? :x : :w
copy = s
m = "w".to_sym
pr = :w.to_proc
@held = :x
p [a].map(&s), [a].map(&c), [a].map(&copy), [a].map(&m), [a].map(&pr), [a].map(&@held)
class A
  def v = 2
end
p [a].map(&s), [a].map(&c), [a].map(&copy), [a].map(&m), [a].map(&pr), [a].map(&@held)
