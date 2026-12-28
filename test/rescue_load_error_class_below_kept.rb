# A method that raises a class below LoadError, named by its path, keeps the
# rescue clause and the constant it writes.
module Lib
  class Missing < LoadError; end
  class Gone < Missing; end
  class Other < StandardError; end
end
def boom(n) = n > 0 ? raise(Lib::Gone, "x") : raise(Lib::Other, "y")
begin
  boom(1)
  Kept = 1
rescue LoadError
  Kept = 2
end
p Kept
begin
  boom(0)
rescue LoadError
  p :load
rescue StandardError => e
  p e.class
end
