# A program that builds a Range of two values keeps a reopened Time's self method a Time, which a Range takes.
class Time; def zz = self; end
class MyT < Time; end
x = MyT.at(5)
y = Time.at(4)
p (y..x.zz).cover?(x.zz), (y..x.zz).class
p (nil..x.zz).class
