# ...a hook defined in both branches of a condition
class Object
  def h = zzz
end
class K
  if ARGV.empty?
    def self.method_missing(n, *a) = "a #{n}"
  else
    def self.method_missing(n, *a) = "b #{n}"
  end
end
puts K.h
class Object
  def go(c) = c.h
  def h1 = zzz(1)
end
puts go(K), K.h1
