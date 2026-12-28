# A top-level method that calls a setter only classes of the program have: it
# raises NoMethodError on main, and runs on an object that has the setter.
class A
  attr_writer :only
  attr_accessor :both
  def seen = [@only, @both]
end
Pt = Struct.new(:member)

def writer = self.only = 4
def accessor
  self.both = 5
end
def member_set
  self.member = "six"
  :done
end

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{label}: #{e.message} #{e.name.inspect}"
end

try(:writer) { writer }
try(:accessor) { accessor }
try(:member_set) { member_set }

a = A.new
try(:writer) { a.send(:writer) }
try(:accessor) { a.send(:accessor) }
p a.seen
pt = Pt.new("one")
try(:member_set) { pt.send(:member_set) }
p pt
try(:other) { Object.new.send(:writer).class }
