# A raised or rescued user exception subclass, and a mixed-in module checked
# via rescue or is_a?, must keep the class-introspection and exception tables.
# present: sp_poly_is_a sp_user_exc_parent sp_user_exc_modules
module Retryable
end

class NetErr < StandardError
  include Retryable
end

begin
  raise NetErr, "boom"
rescue Retryable => e
  puts "#{e.class}:#{e.message}:#{e.is_a?(Retryable)}:#{e.is_a?(StandardError)}"
end
