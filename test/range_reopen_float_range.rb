# A method the program defines in Range runs for a Range of Floats too:
# it had a body for an Integer Range alone, and the call was refused.
class Range
  def foo = :foo
end
p (1..3).foo
p (1.0..2.0).foo
