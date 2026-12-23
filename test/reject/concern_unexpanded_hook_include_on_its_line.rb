# The refusal of concern_unexpanded_hook_block_defines.rb, with the include written on the hook's line: a call
# that is no statement of the hook's text is not exempt for sharing its line.
class Module
  def attr_reader_text(*syms)
    syms.each do |sym|
      class_eval(<<-EOS, __FILE__, __LINE__ + 1)
        def self.#{sym}
          @@#{sym}
        end
      EOS
    end
  end
  alias :cattr_reader_text :attr_reader_text

  def attr_pair_text(*syms)
    attr_reader_text(*syms)
  end
end
p Module.method_defined?(:attr_reader_text), Class.new.respond_to?(:attr_pair_text)
module Concern; def append_features(base); base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block); super; end; def included(base = nil, &block); @_included_block = block if base.nil?; end; end; module Greeter; extend Concern; included do; def hi = :hi; end; def hello = :hello; end; class Person; include Greeter; end; p Person.new.hi, Person.new.hello
