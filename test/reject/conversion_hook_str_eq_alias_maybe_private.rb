# spinel: reject-subclass: comparing a String with a value of class Integer, for which the program defines to_str, is not supported
# A private word that may not run: the alias def does not hide Object's public to_str, so the compare stays refused.
class Object
  def to_str = "o"
end
class Integer
  def ==(o) = :int_eq
end
R = Integer
class R
  private if ARGV.size > 5
  def to_str = "r"
end
p("1" == 1)
