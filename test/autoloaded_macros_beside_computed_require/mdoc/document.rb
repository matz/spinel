require "mdoc/converter"

module Mdoc
  class Document
    def initialize(source) = @source = source

    def method_missing(id, *attr, &block)
      if id.to_s =~ /^to_(\w+)$/ && (name = Utils.camelize($1)) &&
         try_require("converter", name) && Converter.const_defined?(name)
        Converter.const_get(name).convert(@source)
      else
        super
      end
    end

    def try_require(type, name)
      require("mdoc/#{type}/#{Utils.snake_case(name)}")
      true
    rescue LoadError
      true
    end
  end
end
