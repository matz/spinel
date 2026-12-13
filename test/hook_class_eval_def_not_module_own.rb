# A def in `base.class_eval do ... end` in a module's included hook defines
# the method on the including class, when the hook runs: the module itself
# never has it, and the including class has none before the block runs it.
module Opts
  def self.included(base)
    base.class_eval do
      p [:in_hook, method_defined?(:opts)]
      unless method_defined?(:opts)
        def opts = :inst
      end
    end
  end
end

p [:module, Opts.method_defined?(:opts), Opts.instance_methods(false)]

class Links
  p [:before, method_defined?(:opts)]
  include Opts
  p [:after, method_defined?(:opts)]
end
p Links.new.opts
p [:module, Opts.method_defined?(:opts)]

# The shape of a class_attribute-like default the hook sets up only once
# (`unless method_defined?(:default_url_options)`), read through an
# instance method of the module.
module UrlFor
  def self.included(base)
    base.class_eval do
      unless method_defined?(:default_url_options)
        if respond_to?(:new)
          @__opts = nil
          @__opts_set = true
          def self.default_url_options = @__opts_set ? @__opts : superclass.default_url_options
          def self.default_url_options=(val)
            @__opts_set = true
            @__opts = val
          end
          def default_url_options = self.class.default_url_options
        else
          def self.default_url_options=(val)
            raise "a module takes a plain hash"
          end
        end
        self.default_url_options = { host: "example.org" }.freeze
      end
    end
  end

  # (a message naming the module is no eval text: the hook still copies)
  def url_for(_options) = raise(NotImplementedError, "UrlFor#url_for is not here")

  def url_options
    default_url_options
  end
end

class Router
  include UrlFor
end
p Router.new.url_options
p UrlFor.method_defined?(:default_url_options)

# The same hook fired both ways: copied into a class body's include, and
# run as a call where the include is in a `class << self` (whose block
# the module's own def then stands for, as before).
module BothWays
  def self.included(base)
    base.class_eval do
      def both_ways = :both
    end
  end
end

class InBody
  include BothWays
end

class InSingleton
  class << self
    include BothWays
  end
end

p InBody.new.both_ways
p InSingleton.both_ways
