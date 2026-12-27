# A hook's method_defined? guard, and a class whose include may not run, see
# an undef or a visibility word in the program's reopening of a builtin class.
class Array; undef_method :first; end
class String; private :upcase; end
class Hash; protected :keys; end

module Impl
  def first = :impl
  def upcase = :impl
  def keys = :impl
end

module Mix
  def self.included(k)
    k.include Impl unless k.method_defined?(:first)
  end
end
module MixS
  def self.included(k)
    k.include Impl unless k.method_defined?(:upcase)
  end
end
module MixH
  def self.included(k)
    k.include Impl unless k.public_method_defined?(:keys)
  end
end

class GuardA < Array; include Mix; end
class GuardS < String; include MixS; end
class GuardH < Hash; include MixH; end
p GuardA.new([1]).first
p GuardS.new("a").upcase
p GuardH.new.keys

# an include that may not run: what the class reaches behind it
class MaybeA < Array
  include Impl if ARGV.size > 5
end
class MaybeS < String
  include Impl if ARGV.size > 5
end
p MaybeA.method_defined?(:first)
p((MaybeA.new([1]).first rescue $!.class))
p MaybeS.method_defined?(:upcase)
p MaybeS.public_method_defined?(:upcase)
p MaybeS.private_method_defined?(:upcase)
p((MaybeS.new("a").upcase rescue $!.class))

# the builtin's method_missing path: the class's own method_missing answers
class MaybeM < Array
  include Impl if ARGV.size > 5
  def method_missing(n, *a) = "mm:#{n}"
end
p MaybeM.new([1]).first
