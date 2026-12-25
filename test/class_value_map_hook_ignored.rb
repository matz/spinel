class Hooked
  def self.method_missing(n, *a) = [:mm, n, a]
end
class Bare; end
x = [Hooked, Bare]
p x.map { |k| k.zork(7) rescue :nme }
