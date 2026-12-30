# A subclass with its own === whose objects the program never makes: an SS
# value cannot hold one, so String#=== still compares the bytes.
class SS < String
  def ==(o) = true
end
class Unused < SS
  def ===(o) = false
end
p(case "q"; when SS.new("q") then 1; else 0; end)
p(case "z"; when SS.new("q") then 1; else 0; end)
t = SS.new("q")
p(("q" in ^t) ? 1 : 0)
