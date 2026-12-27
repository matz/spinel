# A class's own public_class_method runs in place of the builtin where Class's new is private.
class Class
  private
  def new(*a) = :created
end
class K
  def self.public_class_method(*) = false
  if public_class_method(:new) then puts "true" else puts "false" end
end
begin; p K.new; rescue NoMethodError => e; puts e.message; end
# (one an alias made)
module Hush
  def ignore(*) = false
  alias public_class_method ignore
end
class L
  extend Hush
  if public_class_method(:new) then puts "true" else puts "false" end
end
begin; p L.new; rescue NoMethodError => e; puts e.message; end
