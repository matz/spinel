# `obj.class.m(...)` as a statement where m answers nothing its callers read: the call stands alone, though the call is
# typed by m's last value (a String's handle, an Integer, an Array), behind `&.` too.
class Widget
  def self.put(v)
    $seen = v
    v
  end
  def self.note(v)
    $noted = v
    v
  end
  def self.list(v)
    $listed = v
    v
  end
end
x = Widget.new
x.class.put("b")
p $seen
x&.class.put("c")
p $seen
x&.class&.put("d")
p $seen
x.class.put("e#{$seen}")
p $seen
x.class.note(1)
x&.class.note(2)
p $noted
x&.class&.note(3)
p $noted
x&.class.list([1])
p $listed
y = ARGV.empty? ? nil : x
y&.class&.put("never")
p $seen
