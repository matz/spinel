# A class with a class method to_str as the subject: String#=== calls the
# subject's ==, so a String subclass matcher with its own == is refused.
class SS < String
  def ==(o) = true
end
class C
  def self.to_str = "q"
  def self.==(o) = true
end
s = SS.new("q")
p(case C when s then 1 else 0 end)
