require 'vcukit/parser'
module VcuKit
  class Document
    def initialize(source, options = {})
      @options = options
      parser = source == 'b' ? 'VcuKit' : 'None'
      if Parser.const_defined?(parser)
        @root, @warnings = Parser.const_get(parser).parse(source, @options)
      else
        @root = parser
      end
    end
    def method_missing(id, *attr, &block)
      if id.to_s =~ /^to_(\w+)$/ && (name = $1.capitalize) &&
          try_require('converter', name) && Converter.const_defined?(name)
        output, warnings = Converter.const_get(name).convert(@root, @options)
        output
      else
        super
      end
    end
    def try_require(type, name)
      require("vcukit/#{type}/#{name}")
    rescue LoadError
      false
    end
  end
end
