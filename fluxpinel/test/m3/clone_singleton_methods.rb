# singleton_methods on a clone of an object whose singleton class prepends a
# module: the source's methods and modules are listed unless all is false.
require "strscan"
module Wrapper; def w = 1; def x = [:wrap, super]; private def wp = 1; protected def wq = 1; end
module Inc; def i = 1; end
module Ext; def e = 1; end
class Scanner < StringScanner; def cls = 1; end
class Plain; end
def show(label, o)
  p [label, o.singleton_methods.sort, o.singleton_methods(true).sort, o.singleton_methods(false).sort, o.singleton_class.instance_methods(false).sort, o.singleton_class.private_instance_methods(false).sort]
end
[Scanner.new("abc"), Plain.new].each do |s|
  def s.x = :s
  def s.pr = 1
  def s.pt = 1
  s.singleton_class.send(:private, :pr)
  s.singleton_class.send(:protected, :pt)
  s.extend(Ext)
  s.singleton_class.prepend(Wrapper)
  s.singleton_class.include(Inc)
  show "src", s
  c = s.clone
  show "clone", c
  cc = c.clone
  show "clone2", cc
  show "dup", s.dup
  show "cdup", c.dup
  def c.own = 1
  def cc.own2 = 1
  show "c own", c
  show "cc own", cc
  c3 = c.clone
  show "c3", c3
  def s.later = 1
  show "clone after", c
  c.singleton_class.send(:remove_method, :own)
  c.singleton_class.prepend(Module.new { def cm = 1 })
  c.singleton_class.include(Module.new { def ci = 1 })
  show "c mods", c
end
# prepend only, no own methods
o = Object.new
o.singleton_class.prepend(Wrapper)
show "bare src", o
show "bare clone", o.clone
