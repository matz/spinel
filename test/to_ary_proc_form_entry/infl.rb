module ActiveSupport
  module Inflector
    extend self
    class Inflections
      class Uncountables # :nodoc:
        def to_ary(*, &)
          @members.to_ary(*, &)
        end
      end
      attr_reader :plurals, :singulars, :uncountables, :humans, :acronyms
      def initialize
        @plurals, @singulars, @uncountables, @humans, @acronyms = [], [], Uncountables.new, [], {}
        %w(plurals singulars uncountables humans acronyms).each do |scope|
          instance_variable_set("@#{scope}", orig.public_send(scope).dup)
          end
        end
    end
  end
end
