# A function a package binds with native_func, called with another count of
# arguments than it takes, raises ArgumentError where the call runs.
require "base64"
require "json"
begin
  p Base64.strict_encode64
rescue ArgumentError => e
  p e.message
end
begin
  p Base64.strict_encode64("a", 2)
rescue ArgumentError => e
  p e.message
end
begin
  p JSON.parse("[1]", 2, 3)
rescue ArgumentError => e
  p e.message
end
p Base64.strict_encode64("a"), JSON.parse("[1]"), JSON.generate([1])
