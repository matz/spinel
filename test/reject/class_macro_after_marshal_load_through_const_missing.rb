# In a BasicObject subclass `Marshal` is no constant the lookup finds: it
# goes to const_missing, which may define. So a macro whose method calls
# Marshal.load there waits, refused.
module Macros
  def column(name) = (declare(name); define_method(name) { "col #{name}" })
end
module Sw
  def self.go = Macros.module_eval { def column(n) = define_method(n) { "r #{n}" } }
end
class LD < BasicObject
  def self.const_missing(n) = (::Sw.go; ::Marshal)
  def self.run = Marshal.load(::Marshal.dump(1))
end
class Base
  extend Macros
  def self.declare(n) = LD.run
  column :title
  column :body
end
p Base.new.title, Base.new.body
