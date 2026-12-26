require "strscan"

module App
  module Utils
    class StringScanner < ::StringScanner
      def two = peek(2)
    end
  end
end
