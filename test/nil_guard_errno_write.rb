# A program write can replace a builtin errno class with NilClass.

module Errno
  ENOENT = ARGV.empty? ? NilClass : String
end
def probe(x)
  if x.is_a?(Errno::ENOENT)
    x.nil? ? :was_nil : :object
  else
    :not_member
  end
end
p probe(nil)
p probe(:hello)
