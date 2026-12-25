class Object; def everywhere = "ev"; end
class Q < String
  def method_missing(n, *a) = "mm:#{n}"
end
p Q.new("a").everywhere
