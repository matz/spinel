# A call that runs ahead of a reopening of Regexp or Rational finds the
# builtin's method, or none, until the reopening has run: a direct call, a
# send, a Method, a Symbol's proc, respond_to? and a boxed receiver, for a
# name the builtin has (source) and a new one (desc).
def show(tag)
  re = /ab/
  boxed = [re, 1][0]
  r = []
  r << re.source
  r << re.send(:source)
  r << [re].map(&:source).first
  r << boxed.source
  r << (re.desc rescue "no desc")
  r << (re.send(:desc) rescue "no desc")
  r << (boxed.desc rescue "no desc")
  r << ([re].map(&:desc).first rescue "no desc")
  r << re.respond_to?(:desc)
  r << (re.method(:desc).call rescue "no method")
  puts "#{tag}: #{r.inspect}"
end
def halve(x) = (x.half rescue "no half")

show("before")
p halve(3r)

class Regexp
  def source = "mine"
  def desc = "re #{inspect}"
end
class Rational
  def half = self / 2
end

show("after")
p halve(3r)
n = 0
3.times { |i| n += 1 if Rational(i, 1).half }
p n
