# A const_get with an implicit self in a method of a module that a class
# extends reads the constants of the class's mixins, where the extend
# statement is the first that runs code and a method sends a computed name.
module Validations
  class PresenceValidator; end
end

class Model
  include Validations
end

def send_to(object, name) = object.public_send(name)

module Finder
  def self.extended(base) = send_to(base, :to_s)

  def find(key) = const_get(key)
  def find_suffixed(key) = const_get("#{key}Validator")
end

Model.extend Finder
p Model.find("PresenceValidator")
p Model.find(:PresenceValidator)
p Model.find_suffixed("Presence")

# The module extends itself.
module Self
  extend self
  def lookup(key) = const_get(key)
  class Inner; end
end
p Self.lookup(:Inner)
