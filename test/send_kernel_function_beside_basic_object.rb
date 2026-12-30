# A BasicObject subclass beside a receiver of a Kernel send.
class Blank < BasicObject
  def initialize = nil
end
class Plain; end
def try(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue ::Exception => e
  puts "#{l}: #{e.class}: #{e.message}"
end
def rat(r, a, b) = r.__send__(:Rational, a, b)
def fmt(r, a) = r.__send__(:format, "%05d", a)
def fmt2(r, a) = r.send(:format, "%05d", a)
def out(r, a)
  r.__send__(:puts, a)
  nil
end
def int(r, a) = r.__send__(:Integer, a)
def lam(r, a) = r.send(:Float, a)
p BasicObject.name, Object.const_get(:BasicObject)
[5, "s", nil, Plain.new, Plain, BasicObject.new, Blank.new].each_with_index do |r, i|
  try("rat #{i}") { rat(r, 1, 3) }
  try("fmt #{i}") { fmt(r, 7) }
  try("fmt2 #{i}") { fmt2(r, 7) }
  try("out #{i}") { out(r, 7) }
  try("int #{i}") { int(r, "12") }
  try("lam #{i}") { lam(r, "1.5") }
  try("intlen #{i}") { fmt(r, 8).length + 1 }
end
