# A public_class_method an alias made is the program's own, where Class#new is private.
class Class
  private
  def new(*) = :created
end
module Hush
  def ignore(*) = false
  alias public_class_method ignore
end
class L
  extend Hush
  if public_class_method(:new) then puts "true" else puts "false" end
end
begin; p L.new; rescue NoMethodError => e; puts e.message; end
