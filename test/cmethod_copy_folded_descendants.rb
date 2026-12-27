# Copies of inherited class methods made for subclasses that override a
# sibling: a copy for a class with subclasses of its own takes the
# receiving class, and a copy that calls another such copy (count calls
# find, which reads table) reaches the subclass's override through the
# original's call.
class Base
  def self.table = "base"
  def self.prefix = "b"
  def self.find(id)
    "#{prefix}/#{table}:#{id}"
  end
  def self.count(n)
    t = 0
    i = 0
    while i < n
      t += find(i).size
      i += 1
    end
    t
  end
  def self.report(n) = "#{find(n)} #{count(n)}"
end

class Mid < Base
  def self.table = "mid"
end
class MidA < Mid
  def self.table = "mid_a"
end
class MidB < Mid
end
class MidC < Mid
  def self.prefix = "c"
end

class Other < Base
  def self.prefix = "o"
end
class OtherA < Other
  def self.table = "other_a"
end
class OtherB < Other
end

[Base, Mid, MidA, MidB, MidC, Other, OtherA, OtherB].each do |k|
  p k.find(1)
  p k.count(3)
  p k.report(2)
end
p MidB.find(7), OtherA.count(4), MidC.report(5)
