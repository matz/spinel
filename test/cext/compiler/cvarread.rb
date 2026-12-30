require_relative "cvarread"

class Counted
  @@count = 3
  @@empty = nil
  def self.bump
    @@count += 1
  end
end
class More < Counted; end
class Uncounted; end

p ReadVars.get(Counted, :@@count), ReadVars.known(More, :@@count)
Counted.bump
p ReadVars.count(More), ReadVars.known(Counted, :@@empty), ReadVars.get(More, :@@empty)
p ReadVars.known(Uncounted, :@@count), ReadVars.named(More), ReadVars.named(Uncounted)
begin
  ReadVars.get(Uncounted, :@@count)
rescue NameError => e
  p e.class
end

module Settings
  @@label = "sample"
end
class Configured
  include Settings
end
p ReadVars.get(Settings, :@@label), ReadVars.get(Configured, :@@label)
p ReadVars.known(Counted, :@@other), ReadVars.known(String, :@@count)

class Override < Counted
  def self.class_variable_get(name) = 999
  def self.class_variable_defined?(name) = false
end
p ReadVars.count(Override), ReadVars.known(Override, :@@count)

# The class is picked by what it is: its own ==, a private constant or a missing name plays no part.
class AlwaysEqual
  @@v = 1
  def self.==(other) = true
end
class AfterEqual; @@v = 2; end
p ReadVars.get(AlwaysEqual, :@@v), ReadVars.get(AfterEqual, :@@v), ReadVars.known(AfterEqual, :@@v)

module Outer
  class Inner; @@v = :inner; end
  class Unread; end
  private_constant :Inner, :Unread
  def self.inner = Inner
end
p ReadVars.get(Outer.inner, :@@v), ReadVars.get(Class.new(AfterEqual), :@@v), ReadVars.get(AfterEqual.singleton_class, :@@v)

class Later
  def self.set = @@v = 4
end
p ReadVars.known(Later, :@@v)
Later.set
p ReadVars.get(Later, :@@v)

class String; @@v = 5; end
p ReadVars.get(String, :@@v), ReadVars.known(Integer, :@@v), ReadVars.known(AfterEqual, :v)
begin
  ReadVars.get(Uncounted, :@@v)
rescue NameError => e
  p e.message, e.name, e.receiver
end
