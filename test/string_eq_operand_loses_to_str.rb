# "s" == o hands the String to o's == where o responds to to_str
class T
  def to_str = "t"
  def ==(o) = "T==#{o}#{o.class}" == "T==aString"
end
class U
  def ==(o) = o == 1
end
def eq(s, o) = s == o
p eq("a", T.new), eq("b", T.new), eq("a", U.new), eq("a", "a"), eq(1, U.new)
p U.new == 1
class T
  undef to_str
end
p eq("a", T.new)
class U
  def to_str = "u"
  def ==(o) = o.is_a?(String) ? o.size == 1 : o == 1
end
p eq("a", U.new), eq("ab", U.new), U.new == 1

# ...and the class a later undef takes to_str from still gets the String before it
class Gone
  def to_str = "g"
  def ==(o) = o.upcase == "G"
end
def eq(s, o) = s == o
p eq("g", Gone.new), eq("h", Gone.new)
class Gone
  undef_method :to_str
end
p eq("g", Gone.new)
class Sub < Gone
  def to_str = "s"
end
p eq("g", Sub.new), "x" != Sub.new
