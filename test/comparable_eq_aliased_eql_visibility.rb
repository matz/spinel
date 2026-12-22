# `alias eql? ==` keeps the visibility of Comparable's ==, whatever section it
# is in, and a Hash key calls it and <=> whatever theirs is.
class Section
  include Comparable
  def hash = 0

  private

  def <=>(o) = 0
  alias eql? ==
end
p({ Section.new => 1 }[Section.new], Section.new.eql?(Section.new), Section.new.respond_to?(:eql?))

class PrivEq
  include Comparable
  def <=>(o) = 0
  def hash = 0
  private :==
  alias eql? ==
end
class ProtEq
  include Comparable
  def <=>(o) = 0
  def hash = 0
  protected :==
  alias eql? ==
end
class After
  include Comparable
  def <=>(o) = 0
  def hash = 0
  alias eql? ==
  private :==
end
class Named
  include Comparable
  def <=>(o) = 0
  def hash = 0
  alias eql? ==
  private :eql?
end
p({ PrivEq.new => 1 }[PrivEq.new], { ProtEq.new => 1 }[ProtEq.new], { After.new => 1 }[After.new], { Named.new => 1 }[Named.new])
begin
  PrivEq.new.eql?(PrivEq.new)
rescue NoMethodError => e
  puts e.message
end
begin
  ProtEq.new.eql?(ProtEq.new)
rescue NoMethodError => e
  puts e.message
end
begin
  Named.new.eql?(Named.new)
rescue NoMethodError => e
  puts e.message
end
p After.new.eql?(After.new)
