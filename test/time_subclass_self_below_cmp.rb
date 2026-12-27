# A `<=>` in a class below a Time subclass can answer nil, after a `self` method of Time.
class Stamp < Time; end
class Sub < Stamp
  def <=>(o) = nil
end
class Time
  def me = self
end
x = Stamp.at(1).me
x = Sub.at(1).me if ARGV.empty?
y = x <=> Time.at(4)
p y, y.nil?
