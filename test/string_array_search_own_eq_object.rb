# String#== hands an object that has a to_str to the object's own ==, so a
# search of a String Array finds by it; one without a public to_str is
# never there.
class Foo
  def to_str = "zzz"
  def ==(o) = o == "a"
end
class NoStr
  def ==(o) = true
end
class Hidden
  def ==(o) = true
  private def to_str = "a"
end
class Cmp
  include Comparable
  def to_str = "zzz"
  def <=>(o) = o <=> "a"
end
class Str < String; end
a = ["b", "a", "c", "a"]
f = Foo.new
p a.include?(f), a.member?(f), a.index(f), a.find_index(f), a.rindex(f), a.count(f)
p ["b"].include?(f), ["b"].index(f), ["b"].rindex(f)
p a.include?(NoStr.new), a.index(NoStr.new), a.include?(Hidden.new), a.rindex(Hidden.new)
p a.include?(Cmp.new), a.index(Cmp.new), a.rindex(Cmp.new)
p a.include?(Str.new("c")), a.index(Str.new("c")), a.include?(Object.new)
p a.map(&:upcase).include?(f), a.map(&:dup).rindex(Foo.new)
