module Mdoc
  module Converter
    class Text
      def self.convert(s) = new.convert_h1(s)
      def convert_h(s) = "text: #{s}"
      %w[h1 h2].each { |i| alias_method("convert_#{i}".to_sym, :convert_h) }
    end
  end
end
