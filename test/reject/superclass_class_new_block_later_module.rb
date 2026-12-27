# The same with an include, in a module, and without a superclass.
module N
  class S < Class.new { include Later }
  end

  module Later
  end
end
p N::S.new
