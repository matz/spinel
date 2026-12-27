module Mdoc
  module Utils
    autoload :Configurable, "mdoc/utils/configurable"

    def self.camelize(name) = name.split("_").inject(+"") { |s, x| s << x[0..0].upcase << x[1..-1] }
    def self.snake_case(name) = name.gsub(/([a-z])([A-Z])/, "\\1_\\2").downcase
  end
end
