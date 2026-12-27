# A class method given through another constant for Object, and a lookup hook
# defined by a call, are the singleton class's too.
KO = Object
def KO.x(*) = :z
Object.define_singleton_method(:respond_to_missing?) { |n, q = false| n == :y }
class K
  def self.x(*) = :own
  def self.y = :own_y
  class << self
    begin
      x
      p :ok
    rescue NameError
      p :nox
    end
    p method(:y).class
  end
end
