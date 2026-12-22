# A class variable two holders up a class's ancestors hold (a superclass's
# and an included module's, or a class's own written before it includes
# the module) raises CRuby's RuntimeError where it is read or written; the
# lines before it run.
class Gods
  @@rule = "Uranus"
end
module Olympians
  @@rule = "Zeus"
end
class Titans < Gods
  include Olympians
  def ruler = @@rule
  def rule!(v) = @@rule = v
end
puts "before"
begin
  p Titans.new.ruler
rescue RuntimeError => e
  puts e.message
end
begin
  Titans.new.rule!("Cronus")
rescue RuntimeError => e
  puts e.message
end

class C
  @@x = 1
end
module M
  @@x = 2
end
class C
  include M
  def self.get = @@x
end
begin
  p C.get
rescue RuntimeError => e
  puts e.message
end

# only one holder set: no error
class D
  def self.set = @@y = 3
end
module N
  @@y = 4
end
class D
  include N
  def self.get = @@y
end
p D.get
puts "after"
