# A method the program defines in Range runs with the Range as self. On a
# Range of Strings the call once went through the member Array, so a
# reopened Array method of the same name ran in its place (Array#to_proc's
# [:arr, 1] where CRuby prints [:rng, 1]), and then was refused: the
# method now runs for the Range of Strings.
class Array
  def to_proc = proc { |x| [:arr, x] }
end
class Range
  def to_proc = proc { |x| [:rng, x] }
end
p (1..3).to_proc.call(1)
p ("a".."c").to_proc.call(1)
