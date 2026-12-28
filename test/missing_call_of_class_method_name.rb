# A call in a top-level method of a name that only a class or a module of the
# program defines: main has no such method, so the call raises NoMethodError
# where it runs, and an object that has the method runs it.
class A
  attr_accessor :slot
  define_method(:made) { |x| x }
  def self.on_class = 8
  def only(x) = x * 2
  def bare = 7
  alias other bare
  def pair(a, k: 1) = [a, k]
  def each_of(n) = yield(n)
end

Pt = Struct.new(:member)

module Mo
  def in_module(x) = x
end

$log = []
def note(x) = ($log << x; x)

def go = only(note(4))
def paren = bare()
def keyword
  pair(note(5), k: note(6))
rescue NoMethodError => e
  e.message
end
def with_block = each_of(1) { |x| x + 1 }
def on_self = self.only(1)
def of_attr = slot()
def of_define_method = made(2)
def of_alias = other()
def of_member = member()
def of_class_method = on_class()
def of_module = in_module(note(7))
def used = [only(1), 2]
def assigned
  x = only(8)
  x
end
def in_block = [1, 2].map { |x| only(x) }
def outer = go
def cond(c) = c ? only(9) : :not_called
def rescued
  only(10)
rescue NoMethodError => e
  [e.message, e.name, e.args]
end
def with_ivar
  @seen = 1
  only(@seen)
end
def never = only(11)

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{label}: #{e.message} #{e.name.inspect} #{e.args}"
end

p A.new.only(1), A.new.bare, A.new.pair(1), A.new.each_of(3) { |x| x }
try(:go) { go }
try(:paren) { paren }
try(:keyword) { keyword }
try(:with_block) { with_block }
try(:on_self) { on_self }
try(:attr) { of_attr }
try(:define_method) { of_define_method }
try(:alias) { of_alias }
try(:member) { of_member }
try(:class_method) { of_class_method }
try(:of_module) { of_module }
try(:used) { used }
try(:assigned) { assigned }
try(:in_block) { in_block }
try(:outer) { outer }
try(:cond) { cond(false) }
try(:cond) { cond(true) }
try(:rescued) { rescued }
try(:with_ivar) { with_ivar }
p $log

# the same method on an object that has the name
try(:sent) { A.new.send(:go) }
try(:computed) { A.new.send(["go", "used"].last) }
try(:method) { A.new.method(:go).call }
try(:attr) { A.new.send(:of_attr) }
try(:define_method) { A.new.send(:of_define_method) }
try(:alias) { A.new.send(:of_alias) }
try(:member) { Pt.new("six").send(:of_member) }
try(:other) { Object.new.send(:go) }
