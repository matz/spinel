# A class method every subclass calls runs as a copy of its own, so the parent's
# has no function: a send by a run-time name taken through the method table
# reaches the subclasses' copies, and leaves the parent's row to the send.
class Base
  def self.create!(attrs = {})
    record = new
    record
  end
end

class Article < Base
end

class Code < Base
end

p Article.create!({}).class
p Code.create!.class
name = ARGV.empty? ? "create!" : ARGV[0]
[Article, Code].each { |k| p k.public_send(name).class }

class Other
  def x0 = 0
  def x1 = 1
  def x2 = 2
  def x3 = 3
  def x4 = 4
  def x5 = 5
  def x6 = 6
  def x7 = 7
  def x8 = 8
  def x9 = 9
  def x10 = 10
  def x11 = 11
  def x12 = 12
  def x13 = 13
  def x14 = 14
  def x15 = 15
  def x16 = 16
  def x17 = 17
  def x18 = 18
  def x19 = 19
end

NAMES = %w[x0 x1 x2 x3 x4 x5 x6 x7 x8 x9 x10 x11 x12 x13 x14 x15 x16 x17 x18 x19]
def call0(o, n) = o.public_send(n)
def call1(o, n) = o.public_send(n)
def call2(o, n) = o.public_send(n)
def call3(o, n) = o.public_send(n)
def call4(o, n) = o.public_send(n)
def call5(o, n) = o.public_send(n)
def call6(o, n) = o.public_send(n)
def call7(o, n) = o.public_send(n)
def call8(o, n) = o.public_send(n)
def call9(o, n) = o.public_send(n)
o = Other.new
p [call0(o, NAMES[0]), call1(o, NAMES[1]), call2(o, NAMES[2]), call3(o, NAMES[3]), call4(o, NAMES[4]), call5(o, NAMES[5]), call6(o, NAMES[6]), call7(o, NAMES[7]), call8(o, NAMES[8]), call9(o, NAMES[9])]
