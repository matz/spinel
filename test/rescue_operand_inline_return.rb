# The return leaves the inlined method, not the surrounding match.
def error_class
  return StandardError if yield
  RuntimeError
end
begin
  raise "original"
rescue (error_class { true })
  p $!.message
end
p $!
