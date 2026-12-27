# A class-body macro run through an alias of its name.
class Plain
  def self.make(*names) = names.each { |n| class_eval("def #{n} = :#{n}") }
  class << self
    alias mk make
    alias_method :mk2, :mk
  end
  mk :a
  mk2 :b
end
p Plain.new.a, Plain.new.b

class Base
  def self.make(name) = class_eval("def #{name} = :#{name}")
end
class Sub < Base
  class << self
    alias mk make
  end
  mk :c
end
p Sub.new.c

class Single
  def self.make(name) = class_eval("def #{name} = 4")
  singleton_class.alias_method :mk, :make
  mk :d
end
p Single.new.d
