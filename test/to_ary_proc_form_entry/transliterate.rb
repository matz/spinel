module ActiveSupport
  module Inflector
    def transliterate(string)
      string.unicode_normalize(:nfc)
    end
  end
end
