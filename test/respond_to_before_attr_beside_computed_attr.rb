# respond_to? asked in a class body before the attr_* that makes the method,
# in a program that also gives an attr_* a name only the run knows.

class Unused
  def self.make(name) = attr_reader(name)
end

class Reader
  p new.respond_to?(:go)
  attr_reader :go
  p new.respond_to?(:go)
end

class Writer
  p new.respond_to?(:go=)
  attr_writer :go
  p new.respond_to?(:go=), new.respond_to?(:go)
end

class Defined
  p new.respond_to?(:run)
  def run = 1
  p new.respond_to?(:run)
end

# the attribute made by a class method the body calls
class Made
  def self.make(*names) = names.each { |n| attr_accessor n }
  p new.respond_to?(:a), new.respond_to?(:b=)
  make :a, :b
  p new.respond_to?(:a), new.respond_to?(:b=)
end
