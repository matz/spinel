# A method an undef takes away is missing to a call made after the undef: the
# receiver's method_missing answers it, as CRuby's lookup stops at the undef,
# whether the undef is the class's own, a superclass's or in a module the
# class includes. A call made before the undef still runs the method, and with
# no method_missing the call raises NoMethodError.
class Own
  def hi = :own
  undef hi
  def method_missing(n, *a) = [:own_mm, n, a]
end
p Own.new.hi(1)

class Base
  def hi = :base
end
class Sub < Base
  undef hi
  def method_missing(n, *a) = [:sub_mm, n]
end
p Sub.new.hi
p Base.new.hi

module Gone
  def hi = :gone
  undef hi
end
class Inc
  include Gone
  def method_missing(n, *a) = [:inc_mm, n]
end
p Inc.new.hi

class Later
  def hi = :later
  def method_missing(n, *a) = [:later_mm, n]
end
p Later.new.hi
class Later
  undef hi
end
p Later.new.hi

class Plain
  def hi = :plain
  undef hi
end
begin
  Plain.new.hi
rescue NoMethodError => e
  p e.message
end
