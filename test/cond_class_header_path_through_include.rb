# In a class opened under an `if` the run decides, a class header's path
# (`class Settings::Loader`) finds its first name through the class's
# include (`Plugin::Settings`), as Ruby's lookup does where the body runs:
# the include ran ahead of the header in the same body. The top-level
# Settings::Loader is left as it was.
class Settings
  class Loader
    def source = "app settings"
  end
end
module Plugin
  class Settings
  end
end
if ARGV.empty?
  class Importer
    include Plugin
    class Settings::Loader
      def source = "plugin settings"
    end
    class Settings::Other
      def source = "plugin other"
    end
  end
end
module Outer
  unless ARGV.size > 3
    class Exporter
      include Plugin
      class Settings::Writer
        def source = "plugin writer"
      end
    end
  end
end
puts Settings::Loader.new.source
puts Plugin::Settings::Loader.new.source
puts Plugin::Settings::Other.new.source
puts Plugin::Settings::Writer.new.source
p Settings.const_defined?(:Other, false), Settings.const_defined?(:Writer, false)
