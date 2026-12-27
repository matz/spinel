require_relative "parser/doc"
module Doc
  class Document
    def initialize(name)
      load_kind("parser", name)
      @parser = Parser.const_get(name).new
    end
    def stop = @parser.stop
    def load_kind(type, name)
      require_relative "#{type}/#{name.downcase}"
      true
    rescue LoadError
      true
    end
  end
end
