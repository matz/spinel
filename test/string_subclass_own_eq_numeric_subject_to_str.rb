# A Float subject with a to_str of the program's: String#=== asks the
# subject's ==, and Float#== asks the matcher's == for a value that is no
# number, so the match runs it.
class Float
  def to_str = "z"
end
class SS < String
  def ==(o) = true
end
f = 2.5
p((case f when SS.new("z") then 1 else 0 end))
p((f in ^(SS.new("z"))) ? 1 : 0)
