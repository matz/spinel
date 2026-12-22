# Each class has a hidden include named read. Only Reader calls super.
module Unused
  def read = self.singleton_class.ancestors
end
class Host
  include Unused
  def read = :own
  alias fetch read
end

module Used
  def read = :included
end
class Reader
  include Used
  def read = super
end

p Host.new.read
p Reader.new.read
