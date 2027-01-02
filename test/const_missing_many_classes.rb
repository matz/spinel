# a const_missing of more than sixteen classes: a class value's missing constant runs the nearest one, with that class as self
class Base
  HERE = 1
  def self.const_missing(name) = [self, name]
end
class C0 < Base; end
class C1 < Base; end
class C2 < Base; end
class C3 < Base; end
class C4 < Base; end
class C5 < Base; end
class C6 < Base; end
class C7 < Base; end
class C8 < C7; end
class C9 < C8; end
class C10 < C9; end
class C11 < C10; end
class C12 < C11
  def self.const_missing(name) = [:twelve, super]
end
class C13 < C12; end
class C14 < C13; end
class C15 < C14; end
class C16 < C15; end
class C17 < C16; end
class C18 < Base
  def self.const_missing(name) = raise(NameError, "no #{name} in #{self}")
end
module Mod
  def self.const_missing(name) = name.to_s * 2
end
class Plain; end

def show
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end

list = [Base, C0, C1, C2, C3, C4, C5, C6, C7, C8, C9, C10, C11, C12, C13, C14, C15, C16, C17, C18, Mod, Plain]
names = [:Late, "Later", :HERE]
list.each_with_index do |c, i|
  show { c::Gone }
  show { c.const_get(names[i % 3]) }
end
show { list[3]::Other }
show { list[14]::HERE }
