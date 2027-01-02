# A visibility word, and a constant set either way, in a class body with a rescue of its own
class Hides
  def pub = hid
  private
  def hid = 4
  LAST = Integer("x")
rescue ArgumentError => e
  puts e.message
  LAST = 0
end
p Hides.new.pub, Hides::LAST
begin
  Hides.new.hid
rescue NoMethodError => e
  puts e.message
end
