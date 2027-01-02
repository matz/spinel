# ...where only some classes, or some values of the variable, have one of their own
class Base; end
class Kid < Base
  def define_singleton_method(name, &b) = p([:own, name])
end
b = Base.new
b.define_singleton_method(:zip) { 7 }
p b.zip
k = Kid.new
k.define_singleton_method(:zip) { 7 }
p k.respond_to?(:zip)
def go
  b = Base.new
  b.define_singleton_method(:zap) { 8 }
  b.zap
end
p go

class Own
  def define_singleton_method(name, &b) = p([:own, name])
end
def go(o, other)
  o = Own.new if other
  o.define_singleton_method(:zip) { 1 }
end
go(Own.new, true)
o = Own.new
o.define_singleton_method(:zip) { 1 }
[Own.new].each { |o| o.define_singleton_method(:zap) { 2 } }
q = Base.new
q = Own.new if ARGV.empty?
p o.respond_to?(:zip), q.class
# ...and where a variable is written more than once, by values that all have one or not
r = Own.new
r = Own.new if ARGV.empty?
r.define_singleton_method(:zip) { 1 }
s = Base.new
s = Own.new if ARGV.empty?
s.define_singleton_method(:zip) { 1 }
p r.respond_to?(:zip), s.class
