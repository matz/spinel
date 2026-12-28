# An Integer or Float subject that may answer to_str: Integer#== and Float#==
# ask the matcher's == for a value that is no number, so the match runs it.
class Integer
  def to_str = "z"
end
class Float
  def respond_to_missing?(n, p = false) = n == :to_str
end
class SS < String
  def ==(o) = true
end
i = 3
f = 2.5
p((case i when SS.new("z") then 1 else 0 end))
p((case f when SS.new("z") then 1 else 0 end))
