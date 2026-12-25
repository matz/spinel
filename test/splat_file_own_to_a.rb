# A splatted File answers the program's own File#to_a.
class File
  def to_a = [:own]
end
p [*File.open("/dev/null")]
def m(*a) = p(a)
m(*File.open("/dev/null"))
