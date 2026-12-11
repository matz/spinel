# settings.rb -- the section [fluxpinel] of spin.toml.
#
#   [fluxpinel]
#   native_root = "lib/native.rb"  # the file where the native part starts
#   main = "App.main"              # the method where a native program starts
#   on_stale = "interpret"         # what `xpin run` does with an old native part
#   notice = "on"                  # "off": `xpin run` does not tell what it does
#
# Each value is a string. spin reads the other sections of the file. This
# reader looks at one more thing only: whether [dependencies] has a line.

module Fluxpinel
  module Xpin
    class Settings
      KEYS = %w[native_root main on_stale notice].freeze
      ON_STALE = %w[interpret build ask].freeze
      NOTICE = %w[on off].freeze
      MAIN = /\A[A-Z]\w*(::[A-Z]\w*)*\.[a-z_]\w*[?!]?\z/

      attr_reader :path, :native_root, :main, :on_stale

      # `xpin run` tells what it does with an old native part
      def notice?
        @notice
      end

      # [dependencies] names a package
      def dependencies?
        @dependencies
      end

      def self.read(path)
        raise Failure, "no spin.toml in #{File.dirname(path)}" unless File.file?(path)
        values = {}
        section = nil
        File.readlines(path).each_with_index do |line, i|
          n = i + 1
          line = line.strip
          next if line.empty? || line.start_with?("#")
          if (m = line.match(/\A\[+\s*([^\]]*?)\s*\]+/))
            section = m[1]
            values["dependencies"] = true if section.start_with?("dependencies.")
          elsif section == "dependencies"
            values["dependencies"] = true
          elsif section == "fluxpinel"
            key, value = line.split("=", 2).map(&:strip)
            where = "#{path}:#{n}"
            raise Failure, "#{where}: not a line `name = \"value\"`" if value.nil?
            unless KEYS.include?(key)
              raise Failure, "#{where}: [fluxpinel] has no setting #{key} (the settings: #{KEYS.join(', ')})"
            end
            values[key] = string(value) or raise Failure, "#{where}: the value of #{key} is not a string"
          end
        end
        new(path, values)
      end

      # The text of a TOML string with no line break: "basic" with the
      # escapes \" and \\, or 'literal'. A comment can follow. nil for any
      # other value.
      def self.string(text)
        if (m = text.match(/\A"((?:[^"\\]|\\.)*)"\s*(?:#.*)?\z/))
          m[1].gsub(/\\(.)/) { $1 }
        elsif (m = text.match(/\A'([^']*)'\s*(?:#.*)?\z/))
          m[1]
        end
      end

      def initialize(path, values)
        @path = path
        @native_root = values["native_root"]
        @main = values["main"]
        @on_stale = values["on_stale"] || "interpret"
        @notice = (values["notice"] || "on") == "on"
        @dependencies = values["dependencies"] == true
        unless NOTICE.include?(values["notice"] || "on")
          raise Failure, "#{path}: notice is not one of #{NOTICE.join(', ')}"
        end
        if @main && !@main.match?(MAIN)
          raise Failure, "#{path}: main is not a method of a class or a module (\"App.main\")"
        end
        unless ON_STALE.include?(@on_stale)
          raise Failure, "#{path}: on_stale is not one of #{ON_STALE.join(', ')}"
        end
        raise Failure, "#{path}: main needs native_root, the file that has the method" if @main && !@native_root
      end
    end
  end
end
