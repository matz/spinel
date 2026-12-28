class Base0
  def hi = "base"
end
class A1 < Base0
  def self.inherited(k)
    super
    (@kids ||= []) << k.name
  end
  def self.kids = @kids
end
require_relative "b"
require_relative "c"
