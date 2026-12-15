# A method_defined? in an included hook's base.class_eval block, which the
# load copies into the includer's body at the include, is false before the
# block's own def has run, though a mixin of a module the compiler cannot
# resolve (an include of a splat, under a condition that does not hold)
# stands later in the block: Rails' UrlFor.included sets up
# default_url_options so, once.
module Splatted
  def self.included(base)
    base.class_eval do
      p [:guard, method_defined?(:splatted), public_method_defined?(:splatted)]
      def splatted = :splatted unless method_defined?(:splatted)
      p [:after, method_defined?(:splatted)]
      include(*extra_modules) if respond_to?(:extra_modules)
    end
  end
end

class SplattedHost
  include Splatted
end
p SplattedHost.new.splatted

# A name a builtin answers (Kernel#to_s) stays defined before the block's
# own def of it.
module BuiltinNamed
  def self.included(base)
    base.class_eval do
      p [:builtin, method_defined?(:to_s)]
      def to_s = "host" unless method_defined?(:inspect_me)
      include(*extra_modules) if respond_to?(:extra_modules)
    end
  end
end

class BuiltinHost
  include BuiltinNamed
end
p BuiltinHost.new.to_s
