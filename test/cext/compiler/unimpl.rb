require_relative "unimpl"
begin
  Unimpl.unavailable
rescue NotImplementedError => e
  p e.class, e.message.end_with?("function is unimplemented on this machine")
end
