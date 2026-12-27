module Mdoc
  module Utils
    module Configurable
      def configurable(name)
        table = {}
        singleton_class.send(:define_method, name) { |data| table[data]&.call(data) }
        singleton_class.send(:define_method, "add_#{name}".intern) { |data, &block| table[data] = block }
      end
    end
  end
end
