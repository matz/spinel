class String
  def ==(o) = true
end
s = ARGV.empty? ? "a" : "b"
p s == "zz"
p s != "zz"
t = s + ""
p t == "zz"
