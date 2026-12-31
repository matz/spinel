class Base
  def self.read = :base
  def read = :instance
end
class Child < Base
end
class Other < Base
end

def read(receiver)
  receiver.read
rescue NoMethodError
  :missing
end

3.times { p [read(Child), read(Child.new), read(Other)] }
class Base
  def self.read = :changed
end
p read(Child)
module Extra
  def read = :extended
end
Child.extend(Extra)
p read(Child), read(Other)
class << Child
  def read = :own
end
p read(Child)
class << Child
  remove_method :read
end
p read(Child)
class << Child
  undef_method :read
end
p read(Child), read(Other)
class Child
  def self.read = :restored
end
GC.start
p read(Child), read(Child.new)
