module Mdoc
  module Converter
    class Html
      def self.convert(s) = new.convert_h1(s)
      def convert_h(s) = "html: #{s}"
      %w[h1 h2].each { |i| alias_method("convert_#{i}".to_sym, :convert_h) }
    end
  end
end
