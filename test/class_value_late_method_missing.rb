# A receiver that may be an object or a class: a class-side method_missing
# answers only from when it is defined, whichever way it comes, and for the
# classes below its own.
class Inst
  def method_missing(n, *a) = [:inst, n, a]
  def respond_to_missing?(n, p = false) = true
end
class A; end
class B < A; end
class C; end
class D; end
class E; end

module Hook
  def self.extended(k)
    k.define_singleton_method(:method_missing) { |n, *a| [:hook, n, a] }
  end
end

def pick(i) = [Inst.new, A, B, C, D, E, 5][i]
def ask(i)
  p pick(i).zork(i)
rescue NoMethodError
  puts "none #{i}"
end
def show = 7.times { |i| ask(i) }

show
class B
  def self.method_missing(n, *a) = [:kid, n, a]
end
class << C
  def method_missing(n, *a) = [:sclass, name, n, a]
end
show
class A
  def self.method_missing(n, *a) = [:parent, name, n, a]
end
D.define_singleton_method(:method_missing) { |n, *a| [:dsm, n, a] }
class E
  extend Hook
end
show
class B
  class << self
    remove_method :method_missing
  end
end
show
