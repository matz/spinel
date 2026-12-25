module Retryable; end
module Deep; include Retryable; end
class AppError < StandardError; include Deep; end
begin
  raise AppError
rescue => e
  p e.is_a?(Retryable), Retryable === e, e.class.include?(Retryable)
  p (case e when Retryable then :ret else :none end)
end
begin
  begin; raise AppError; rescue Retryable; puts "rescued"; end
rescue => e
  puts "escaped"
end
