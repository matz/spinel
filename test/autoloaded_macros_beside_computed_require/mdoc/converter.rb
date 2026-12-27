require "mdoc/utils"

module Mdoc
  module Converter
    autoload :Html, "mdoc/converter/html"
    autoload :Text, "mdoc/converter/text"
    extend ::Mdoc::Utils::Configurable

    configurable(:highlighter)

    ["Minted", "Rouge"].each do |klass_name|
      kn_down = klass_name.downcase.intern
      add_highlighter(kn_down) { |data| "#{klass_name} for #{data}" }
    end
  end
end
