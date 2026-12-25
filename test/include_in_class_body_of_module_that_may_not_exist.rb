# An include, prepend or extend in a class body of a module whose header
# may not have run raises NameError where it runs, as CRuby's lookup does,
# and mixes the module in where the header ran.
if ARGV.size > 5
  module Dyn
    def hi = :dyn
  end
end
begin
  class Baz
    include Dyn
    p :not_reached
  end
rescue NameError => e
  p e.message
end
begin
  class Pre
    prepend Dyn
  end
rescue NameError => e
  p e.message
end
begin
  class Ext
    extend Dyn
  end
rescue NameError => e
  p e.message
end
if ARGV.empty?
  module Dyn2
    def hi = :d2
  end
end
class Baz2
  include Dyn2
end
p Baz2.new.hi
