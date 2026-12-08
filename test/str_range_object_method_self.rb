# A String Range is self in a method the program defines in Object, not
# the Array of its members
class Object
  def me
    self
  end

  def describe(tag)
    "#{tag}: #{self.class} #{inspect}"
  end
end
r = ("A".."C").me
p r.exclude_end?
p r
p ("a"..."c").me.exclude_end?
puts ("x".."z").describe("r")
p ("a".."c").map(&:upcase)
p (1..2).me.exclude_end?
