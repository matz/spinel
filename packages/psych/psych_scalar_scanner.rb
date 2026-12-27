# Spinel bundled `psych`: Psych::ScalarScanner and Psych::ClassLoader, for
# programs that read a plain scalar's text as Psych does. An add-on of
# `require "psych"` as psych_nodes.rb is, apart from it because it requires
# date: ScalarScanner#tokenize answers a Date for a date, as Psych's does,
# and a program that names neither class compiles without the date package.

require "psych"
require "date"

module Psych
  # Psych's class loader: here only what a ScalarScanner is made with.
  class ClassLoader
    def initialize
      @cache = {}
    end

    class Restricted < ClassLoader
      def initialize(classes, symbols)
        super()
        @classes = classes
        @symbols = symbols
      end
    end
  end

  # Psych::ScalarScanner: what a plain scalar's text means, the rules a load
  # reads a document's scalars by (SpResolver).
  class ScalarScanner
    attr_reader :class_loader

    def initialize(class_loader, strict_integer: false)
      @class_loader = class_loader
      @strict_integer = strict_integer
      @res = SpResolver.new([], [], strict_integer, true, false, true)
    end

    def tokenize(string) = @res.tokenize(string)
  end
end
